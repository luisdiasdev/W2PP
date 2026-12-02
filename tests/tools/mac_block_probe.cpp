/*
 * MAC block login probe.
 *
 * Acts as the DBSrv stub and as one or two game clients so the headless TMSrv
 * login path can be exercised without PostgreSQL:
 *
 *   1. binds the DB port and waits for the TMSrv link;
 *   2. connects to the game port, sends the init handshake and a real
 *      _MSG_AccountLogin carrying the requested MAC;
 *   3. answers the forwarded _MSG_DBAccountLogin with a successful
 *      _MSG_DBCNFAccountLogin;
 *   4. reports whether the client was blocked (_MSG_MessagePanel without a
 *      _MSG_CNFAccountLogin) or allowed (_MSG_CNFAccountLogin).
 *
 * usage: mac_block_probe <a> <b> <c> <d> <account> <mode> [ready] [trigger]
 *
 *   mode = blocked          the first login must be rejected
 *   mode = allowed          the first login must proceed
 *   mode = reload-blocked   the first login must proceed; then the probe
 *                           touches <ready>, waits for <trigger>, and expects
 *                           a second login to be rejected (used to check
 *                           `reloadsecurity`)
 *
 * Exit code 0 means the expected outcomes were observed. 77 is a timeout.
 */

#include "../../Code/Basedef.h"
#include "../../Code/net/Connection.h"
#include "../../Code/net/Connector.h"
#include "../../Code/net/FrameCodec.h"
#include "../../Code/net/Protocol.h"
#include "../../Code/net/Session.h"

#include <asio.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <memory>
#include <string>

namespace
{

struct ProbeState
{
	asio::io_context *context = nullptr;
	net::Connection gameConnection;
	std::shared_ptr<net::Session> gameSession;

	int mac[4] = {0, 0, 0, 0};
	std::string account;
	bool reloadMode = false;
	int phase = 0;
	bool phaseStarted = false;
	bool phaseResolved = false;
	bool sawPanel = false;
	bool sawConfirm = false;
	bool done = false;
	bool ok = false;
	int exitCode = 1;
};

void Finish(ProbeState &state, bool ok, int exitCode)
{
	if (state.done)
		return;

	state.done = true;
	state.ok = ok;
	state.exitCode = exitCode;
	state.context->stop();
}

void TouchFile(const std::string &path)
{
	std::ofstream out(path, std::ios::binary | std::ios::trunc);
	out << "ready\n";
}

bool FileExists(const std::string &path)
{
	std::ifstream in(path, std::ios::binary);
	return in.good();
}

class Probe
{
public:
	explicit Probe(ProbeState &state) : state_(state) {}

	void Start()
	{
		retry_ = std::make_shared<asio::steady_timer>(*state_.context);

		asio::ip::tcp::acceptor acceptor(*state_.context,
			asio::ip::tcp::endpoint(asio::ip::tcp::v4(), DB_PORT));
		acceptor.listen();
		acceptor_ = std::move(acceptor);

		StartAccept();
		StartPhase(0);

		timeout_.expires_after(std::chrono::seconds(30));
		timeout_.async_wait(
			[this](const asio::error_code &)
			{
				Finish(state_, false, 77);
			});
	}

private:
	void StartAccept()
	{
		dbSocket_ = std::make_shared<asio::ip::tcp::socket>(*state_.context);

		acceptor_.async_accept(*dbSocket_,
			[this](const asio::error_code &error)
			{
				if (state_.done)
					return;

				if (error)
				{
					StartAccept();
					return;
				}

				// TMSrv sends the four-byte init code before its first frame.
				// Consume it here: a session created with requireInit=false
				// would parse it as a frame header.
				dbInit_ = std::make_shared<std::uint32_t>(0);
				asio::async_read(*dbSocket_,
					asio::buffer(dbInit_.get(), sizeof(*dbInit_)),
					[this](const asio::error_code &readError, std::size_t)
					{
						if (state_.done || readError)
							return;

						std::shared_ptr<net::Session> session =
							std::make_shared<net::Session>(*state_.context,
								std::move(*dbSocket_),
								net::SessionMode::Framed, false);
						dbSession_ = session;

						session->SetFrameHandler(
							[this](std::uint8_t *frame, std::size_t)
							{
								AnswerLogin(frame);
							});

						session->Start();
						StartAccept();
					});
			});
	}

	void AnswerLogin(std::uint8_t *frame)
	{
		const net::HeaderFields fields = net::ParseHeader(frame);

		if (fields.type != _MSG_DBAccountLogin)
			return;

		const MSG_AccountLogin *login =
			reinterpret_cast<const MSG_AccountLogin *>(frame);

		MSG_DBCNFAccountLogin reply;
		std::memset(&reply, 0, sizeof(reply));
		reply.Type = _MSG_DBCNFAccountLogin;
		reply.Size = sizeof(reply);
		reply.ID = login->ID;
		std::memcpy(reply.AccountName, login->AccountName,
			sizeof(reply.AccountName));

		dbConnection_.Attach(dbSession_);
		dbConnection_.SendOneMessage(reinterpret_cast<char *>(&reply),
			sizeof(reply));
	}

	void StartPhase(int phase)
	{
		state_.phase = phase;
		state_.phaseStarted = true;
		state_.phaseResolved = false;
		state_.sawPanel = false;
		state_.sawConfirm = false;

		if (state_.gameSession)
		{
			state_.gameSession->ForceClose();
			state_.gameSession.reset();
		}

		state_.gameConnection.Detach();

		connector_ = std::make_shared<net::Connector>(*state_.context);
		retry_ = std::make_shared<asio::steady_timer>(*state_.context);
		Connect();
	}

	void Connect()
	{
		if (state_.done)
			return;

		connector_->Connect("127.0.0.1", GAME_PORT, "0.0.0.0", true,
			[this](asio::ip::tcp::socket socket)
			{
				OnGameConnected(std::move(socket));
			},
			[this](const std::string &)
			{
				if (state_.done)
					return;

				// The game listener starts only after TMSrv connects to the
				// DB stub, so retry until it is up.
				retry_->expires_after(std::chrono::milliseconds(200));
				retry_->async_wait(
					[this](const asio::error_code &)
					{
						Connect();
					});
			});
	}

	void OnGameConnected(asio::ip::tcp::socket socket)
	{
		if (state_.done)
			return;

		const int phase = state_.phase;

		state_.gameSession = std::make_shared<net::Session>(*state_.context,
			std::move(socket), net::SessionMode::Framed, false);
		state_.gameConnection.Attach(state_.gameSession);

		state_.gameSession->SetFrameHandler(
			[this, phase](std::uint8_t *frame, std::size_t)
			{
				if (state_.done || state_.phase != phase
					|| state_.phaseResolved)
					return;

				const net::HeaderFields fields = net::ParseHeader(frame);

				if (fields.type == _MSG_MessagePanel)
					state_.sawPanel = true;

				if (fields.type == _MSG_CNFAccountLogin)
				{
					state_.sawConfirm = true;

					if (ExpectedBlocked())
						return;

					PhaseSucceeded();
				}
			});

		state_.gameSession->SetCloseHandler(
			[this, phase]()
			{
				if (state_.done || state_.phase != phase
					|| state_.phaseResolved)
					return;

				if (ExpectedBlocked() && state_.sawPanel
					&& !state_.sawConfirm)
					PhaseSucceeded();
				else
					Finish(state_, false, 1);
			});

		state_.gameSession->SetErrorHandler(
			[this, phase](const char *)
			{
				if (state_.done || state_.phase != phase
					|| state_.phaseResolved)
					return;

				if (ExpectedBlocked() && !state_.sawConfirm)
					PhaseSucceeded();
				else
					Finish(state_, false, 1);
			});

		state_.gameSession->Start();

		MSG_AccountLogin login;
		std::memset(&login, 0, sizeof(login));
		login.Type = _MSG_AccountLogin;
		login.Size = sizeof(login);
		login.ID = 0;
		login.ClientVersion = APP_VERSION;
		std::strncpy(login.AccountName, state_.account.c_str(),
			sizeof(login.AccountName) - 1);
		std::strncpy(login.AccountPassword, "probe",
			sizeof(login.AccountPassword) - 1);

		for (int i = 0; i < 4; ++i)
			login.AdapterName[i] = state_.mac[i];

		state_.gameConnection.SendOneMessage(
			reinterpret_cast<char *>(&login), sizeof(login));
	}

	bool ExpectedBlocked() const
	{
		if (state_.reloadMode)
			return state_.phase == 1;

		return expectedBlocked_;
	}

	void PhaseSucceeded()
	{
		if (state_.phaseResolved)
			return;

		state_.phaseResolved = true;

		if (!state_.reloadMode)
		{
			Finish(state_, true, 0);
			return;
		}

		if (state_.phase == 0)
		{
			TouchFile(readyPath_);
			WaitForTrigger();
			return;
		}

		Finish(state_, true, 0);
	}

	void WaitForTrigger()
	{
		if (state_.done)
			return;

		if (!triggerPath_.empty() && FileExists(triggerPath_))
		{
			StartPhase(1);
			return;
		}

		retry_->expires_after(std::chrono::milliseconds(100));
		retry_->async_wait(
			[this](const asio::error_code &)
			{
				WaitForTrigger();
			});
	}

public:
	void SetExpectedBlocked(bool expected) { expectedBlocked_ = expected; }
	void SetReadyPath(const std::string &path) { readyPath_ = path; }
	void SetTriggerPath(const std::string &path) { triggerPath_ = path; }

private:
	ProbeState &state_;
	asio::ip::tcp::acceptor acceptor_{*state_.context};
	asio::steady_timer timeout_{*state_.context};
	std::shared_ptr<asio::steady_timer> retry_;
	std::shared_ptr<asio::ip::tcp::socket> dbSocket_;
	std::shared_ptr<std::uint32_t> dbInit_;
	std::shared_ptr<net::Session> dbSession_;
	net::Connection dbConnection_;
	std::shared_ptr<net::Connector> connector_;
	bool expectedBlocked_ = false;
	std::string readyPath_;
	std::string triggerPath_;
};

} // namespace

int main(int argc, char **argv)
{
	if (argc < 7)
	{
		std::fprintf(stderr, "usage: mac_block_probe <a> <b> <c> <d> "
			"<account> <blocked|allowed|reload-blocked> [ready] [trigger]\n");
		return 2;
	}

	ProbeState state;

	for (int i = 0; i < 4; ++i)
	{
		state.mac[i] = std::atoi(argv[1 + i]);

		if (state.mac[i] < 0 || state.mac[i] > 255)
		{
			std::fprintf(stderr, "invalid MAC octet: %s\n", argv[1 + i]);
			return 2;
		}
	}

	state.account = argv[5];
	const std::string mode = argv[6];

	state.reloadMode = mode == "reload-blocked";

	if (!state.reloadMode && mode != "blocked" && mode != "allowed")
	{
		std::fprintf(stderr, "unknown mode: %s\n", mode.c_str());
		return 2;
	}

	if (state.reloadMode && argc < 9)
	{
		std::fprintf(stderr, "reload-blocked needs a ready and a trigger "
			"file path\n");
		return 2;
	}

	asio::io_context context;
	state.context = &context;

	Probe probe(state);
	probe.SetExpectedBlocked(mode == "blocked");
	probe.SetReadyPath(argc > 7 ? argv[7] : "");
	probe.SetTriggerPath(argc > 8 ? argv[8] : "");

	try
	{
		probe.Start();
		context.run();
	}
	catch (const std::exception &error)
	{
		std::fprintf(stderr, "probe error: %s\n", error.what());
		return 1;
	}

	std::printf("probe account=%s mac=%d.%d.%d.%d mode=%s panel=%d "
		"confirm=%d result=%s\n",
		state.account.c_str(), state.mac[0], state.mac[1], state.mac[2],
		state.mac[3], mode.c_str(), state.sawPanel ? 1 : 0,
		state.sawConfirm ? 1 : 0, state.ok ? "ok" : "failed");
	std::fflush(stdout);

	// The probe owns sockets whose destructors can wait on a stopped
	// io_context; skip teardown in this short-lived diagnostic tool.
	std::_Exit(state.exitCode);
}
