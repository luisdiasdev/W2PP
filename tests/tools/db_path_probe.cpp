/*
 * Protocol-level DBSrv path probe.
 *
 * Drives the game and NP admin protocols against a running DBSrv so the
 * character create/delete/arch/transfer, capsule put-in/take-out and admin
 * request/save/disable/enable paths can be verified without TMSrv or a game
 * client. The tool also plays the redirect server used by the transfer path.
 *
 * usage:
 *   db_path_probe login  <host> <port> <account> <password>
 *   db_path_probe cargo  <host> <port> <account> <password>
 *   db_path_probe create <host> <port> <account> <password> <slot> <class> <name>
 *   db_path_probe delete <host> <port> <account> <password> <slot> <name> <delete-password>
 *   db_path_probe arch   <host> <port> <account> <password> <class> <name> <face> <mortal-slot>
 *   db_path_probe putin  <host> <port> <account> <password> <slot>
 *   db_path_probe info   <host> <port> <index>
 *   db_path_probe out    <host> <port> <account> <password> <slot> <new-name>
 *   db_path_probe transfer <host> <port> <account> <password> <slot> <old-name> <new-name>
 *
 *   db_path_probe hold-online <host> <port> <account> <password> <slot>
 *
 *   db_path_probe admin-request <host> <port> <admin> <admin-password> <target>
 *   db_path_probe admin-save    <host> <port> <admin> <admin-password> <target> <coin>
 *   db_path_probe admin-donate  <host> <port> <admin> <admin-password> <target> <amount>
 *   db_path_probe admin-disable <host> <port> <admin> <admin-password> <target> <year> <year-day>
 *   db_path_probe admin-enable  <host> <port> <admin> <admin-password> <target>
 *
 *   db_path_probe redirect <port>
 *
 * Exit codes: 0 expected success, 2 protocol refusal, 3 connect failure,
 * 4 no reply before the timeout, 64 usage error.
 */

#include "../../Code/Basedef.h"
#include "../../Code/net/Acceptor.h"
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
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace
{

const int kSuccess = 0;
const int kRefused = 2;
const int kConnectFailed = 3;
const int kNoReply = 4;
const int kUsage = 64;

void SetText(char *destination, std::size_t capacity, const std::string &value)
{
	if (destination == nullptr || capacity == 0)
		return;

	std::memset(destination, 0, capacity);
	std::strncpy(destination, value.c_str(), capacity - 1);
}

std::string Arg(char **argv, int argc, int index)
{
	return index < argc ? std::string(argv[index]) : std::string();
}

/*
 * Game-side probe. One connection, one login/session, one operation.
 */
class GameProbe
{
public:
	GameProbe(asio::io_context &context, std::string action,
		std::vector<std::string> args)
		: context_(context)
		, action_(std::move(action))
		, args_(std::move(args))
		, timer_(context)
	{
	}

	bool Start(const std::string &host, int port)
	{
		connector_ = std::make_shared<net::Connector>(context_);

		connector_->Connect(host, static_cast<unsigned short>(port), "0.0.0.0",
			true,
			[this](asio::ip::tcp::socket socket)
			{
				connected_ = true;

				session_ = std::make_shared<net::Session>(
					context_, std::move(socket), net::SessionMode::Framed,
					false);
				connection_.Attach(session_);

				session_->SetFrameHandler(
					[this](std::uint8_t *frame, std::size_t size)
					{
						OnFrame(frame, size);
					});

				session_->SetCloseHandler(
					[this]()
					{
						if (!finished_)
						{
							std::printf("result=closed\n");
							Finish(kRefused, false);
						}
					});

				session_->SetErrorHandler(
					[](const char *reason)
					{
						std::printf("session error: %s\n",
							reason != nullptr ? reason : "");
					});

				session_->Start();
				SendInitial();
			},
			[this](const std::string &error)
			{
				std::printf("connect error: %s\n", error.c_str());
				connected_ = false;
				Finish(kConnectFailed, false);
			});

		return true;
	}

	void ArmTimeout(int seconds)
	{
		timer_.expires_after(std::chrono::seconds(seconds));
		timer_.async_wait(
			[this](const asio::error_code &error)
			{
				if (!error && !finished_)
				{
					std::printf("result=timeout\n");
					Finish(action_ == "info" ? kRefused : kNoReply, false);
				}
			});
	}

	int Outcome() const { return outcome_; }
	bool Connected() const { return connected_; }
	bool NeedsSecure() const
	{
		return action_ == "login" || action_ == "create"
			|| action_ == "delete" || action_ == "arch"
			|| action_ == "hold-online";
	}

	void Finish(int outcome, bool cleanup)
	{
		if (finished_)
			return;

		finished_ = true;
		outcome_ = outcome;

		if (cleanup && loggedIn_ && session_ && session_->IsOpen())
		{
			MSG_STANDARD message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_DBNoNeedSave;
			message.ID = static_cast<short>(playerId_);
			message.Size = sizeof(message);
			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
		}

		timer_.cancel();
		timer_.expires_after(std::chrono::milliseconds(400));
		timer_.async_wait([this](const asio::error_code &) { context_.stop(); });
	}

private:
	void SendInitial()
	{
		if (action_ == "info")
		{
			// Capsule info needs an accepted connection but no login.
			loggedIn_ = true;
			secureDone_ = true;
			SendOperation();
			return;
		}

		SendLogin();
	}

	void SendLogin()
	{
		MSG_AccountLogin login;
		std::memset(&login, 0, sizeof(login));

		login.Type = _MSG_DBAccountLogin;
		login.Size = sizeof(login);
		login.ID = static_cast<short>(playerId_);
		login.ClientVersion = APP_VERSION;

		SetText(login.AccountName, sizeof(login.AccountName), args_[0]);
		SetText(login.AccountPassword, sizeof(login.AccountPassword),
			args_.size() > 1 ? args_[1] : "");

		std::printf("login account=%s\n", login.AccountName);
		std::fflush(stdout);

		connection_.SendOneMessage(reinterpret_cast<char *>(&login),
			sizeof(login));
	}

	void SendSecure()
	{
		MSG_AccountSecure message;
		std::memset(&message, 0, sizeof(message));
		message.Type = _MSG_AccountSecure;
		message.Size = sizeof(message);
		message.ID = static_cast<short>(playerId_);
		SetText(message.NumericToken, sizeof(message.NumericToken), "1234");
		message.ChangeNumeric = 0;

		connection_.SendOneMessage(reinterpret_cast<char *>(&message),
			sizeof(message));
	}

	void SendOperation()
	{
		if (action_ == "info")
		{
			MSG_STANDARDPARM message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_DBCapsuleInfo;
			message.Size = sizeof(message);
			message.ID = static_cast<short>(playerId_);
			message.Parm = std::atoi(args_[0].c_str());

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		if (action_ == "login")
		{
			for (int slot = 0; slot < MOB_PER_ACCOUNT; ++slot)
			{
				if (loginNames_[slot][0] != '\0')
					std::printf("character slot=%d name=%s\n", slot,
						loginNames_[slot]);
			}

			std::printf("result=admitted\n");
			Finish(kSuccess, true);
			return;
		}

		if (action_ == "cargo")
		{
			PrintCargo();
			Finish(kSuccess, true);
			return;
		}

		if (action_ == "create")
		{
			MSG_CreateCharacter message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_DBCreateCharacter;
			message.Size = sizeof(message);
			message.ID = static_cast<short>(playerId_);
			message.Slot = std::atoi(args_[2].c_str());
			message.MobClass = std::atoi(args_[3].c_str());
			SetText(message.MobName, sizeof(message.MobName), args_[4]);

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		if (action_ == "delete")
		{
			MSG_DeleteCharacter message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_DBDeleteCharacter;
			message.Size = sizeof(message);
			message.ID = static_cast<short>(playerId_);
			message.Slot = std::atoi(args_[2].c_str());
			SetText(message.MobName, sizeof(message.MobName), args_[3]);
			SetText(message.Password, sizeof(message.Password), args_[4]);

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		if (action_ == "arch")
		{
			MSG_DBCreateArchCharacter message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_DBCreateArchCharacter;
			message.Size = sizeof(message);
			message.ID = static_cast<short>(playerId_);
			message.MobClass = std::atoi(args_[2].c_str());
			SetText(message.MobName, sizeof(message.MobName), args_[3]);
			message.MortalFace = std::atoi(args_[4].c_str());
			message.MortalSlot = std::atoi(args_[5].c_str());

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		if (action_ == "putin")
		{
			MSG_STANDARDPARM message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_DBPutInCapsule;
			message.Size = sizeof(message);
			message.ID = static_cast<short>(playerId_);
			message.Parm = std::atoi(args_[2].c_str());

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		if (action_ == "hold-online")
		{
			MSG_CharacterLogin message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_DBCharacterLogin;
			message.Size = sizeof(MSG_CharacterLogin);
			message.ID = static_cast<short>(playerId_);
			message.Slot = std::atoi(args_[2].c_str());
			message.Force = 0;

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		if (action_ == "out")
		{
			int position = -1;
			int capsuleId = 0;

			for (int i = 0; i < MAX_CARGO; ++i)
			{
				if (loginCargo_[i].sIndex == 3443)
				{
					position = i;
					capsuleId = static_cast<int>(loginCargo_[i].stEffect[0].cValue) * 256
						+ static_cast<int>(loginCargo_[i].stEffect[1].cValue);
					break;
				}
			}

			if (position < 0)
			{
				std::printf("result=no-capsule-item\n");
				Finish(kRefused, true);
				return;
			}

			std::printf("capsuleid=%d position=%d\n", capsuleId, position);

			MSG_DBOutCapsule message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_DBOutCapsule;
			message.Size = sizeof(message);
			message.ID = static_cast<short>(playerId_);
			message.Slot = std::atoi(args_[2].c_str());
			message.SourType = ITEM_PLACE_CARGO;
			message.SourPos = position;
			SetText(message.MobName, sizeof(message.MobName), args_[3]);

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		if (action_ == "transfer")
		{
			MSG_ReqTransper message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_ReqTransper;
			message.Size = sizeof(message);
			message.ID = static_cast<short>(playerId_);
			message.Slot = std::atoi(args_[2].c_str());
			SetText(message.OldName, sizeof(message.OldName), args_[3]);
			SetText(message.NewName, sizeof(message.NewName), args_[4]);

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		std::printf("result=unknown-action\n");
		Finish(kUsage, true);
	}

	void OnFrame(std::uint8_t *frame, std::size_t size)
	{
		const net::HeaderFields fields = net::ParseHeader(frame);

		std::printf("frame type=%d id=%d size=%zu\n", fields.type, fields.id,
			size);
		std::fflush(stdout);

		(void)size;

		if (!loggedIn_)
		{
			switch (fields.type)
			{
			case _MSG_DBCNFAccountLogin:
			{
				loggedIn_ = true;

				const MSG_DBCNFAccountLogin *reply =
					reinterpret_cast<const MSG_DBCNFAccountLogin *>(frame);

				if (action_ == "out" || action_ == "cargo")
				{
					std::memcpy(loginCargo_, reply->Cargo, sizeof(loginCargo_));
					loginCoin_ = reply->Coin;
				}

				if (action_ == "login")
				{
					for (int slot = 0; slot < MOB_PER_ACCOUNT; ++slot)
						SetText(loginNames_[slot], NAME_LENGTH,
							std::string(reply->sel.Name[slot],
								strnlen(reply->sel.Name[slot], NAME_LENGTH)));
				}

				if (NeedsSecure())
					SendSecure();
				else
					SendOperation();
			}
			break;

			case _MSG_DBAccountLoginFail_Account:
			case _MSG_DBAccountLoginFail_Pass:
			case _MSG_DBAccountLoginFail_Block:
				std::printf("result=login-refused type=%d\n", fields.type);
				Finish(kRefused, false);
				break;

			default:
				break;
			}

			return;
		}

		if (NeedsSecure() && !secureDone_)
		{
			if (fields.type == _MSG_AccountSecure)
			{
				secureDone_ = true;
				SendOperation();
			}
			else if (fields.type == _MSG_AccountSecureFail)
			{
				std::printf("result=secure-refused\n");
				Finish(kRefused, true);
			}

			return;
		}

		switch (fields.type)
		{
		case _MSG_DBCNFNewCharacter:
			std::printf("result=created\n");
			Finish(kSuccess, true);
			break;

		case _MSG_DBCNFDeleteCharacter:
			std::printf("result=deleted\n");
			Finish(kSuccess, true);
			break;

		case _MSG_DBCNFArchCharacterSucess:
		{
			const MSG_STANDARDPARM *reply =
				reinterpret_cast<const MSG_STANDARDPARM *>(frame);
			std::printf("result=arch-created slot=%d\n", reply->Parm);
			Finish(kSuccess, true);
		}
		break;

		case _MSG_DBCNFCapsuleSucess:
			std::printf("result=capsule-sealed\n");
			Finish(kSuccess, true);
			break;

		case _MSG_DBNewCharacterFail:
		case _MSG_DBDeleteCharacterFail:
			std::printf("result=fail type=%d\n", fields.type);
			Finish(kRefused, true);
			break;

		case _MSG_DBCNFCapsuleCharacterFail:
		case _MSG_DBCNFCapsuleCharacterFail2:
			std::printf("result=capsule-fail type=%d\n", fields.type);
			Finish(kRefused, true);
			break;

		case _MSG_ReqTransper:
		{
			const MSG_ReqTransper *reply =
				reinterpret_cast<const MSG_ReqTransper *>(frame);
			std::printf("result=transfer result=%d\n", reply->Result);
			Finish(reply->Result == 0 ? kSuccess : kRefused, true);
		}
		break;

		case _MSG_CNFDBCapsuleInfo:
		{
			const MSG_CNFDBCapsuleInfo *reply =
				reinterpret_cast<const MSG_CNFDBCapsuleInfo *>(frame);
			std::printf("result=capsule-info index=%d class=%d level=%d\n",
				reply->Index, reply->Capsule.SubClass,
				reply->Capsule.LevelSub);
			Finish(kSuccess, false);
		}
		break;

		case _MSG_DBCNFCharacterLogin:
		{
			const MSG_CNFCharacterLogin *reply =
				reinterpret_cast<const MSG_CNFCharacterLogin *>(frame);

			if (action_ == "hold-online")
			{
				std::printf("online slot=%d name=%s\n", reply->Slot,
					reply->mob.MobName);
				std::fflush(stdout);
			}
		}
		break;

		case _MSG_DBSendItem:
		{
			const MSG_DBSendItem *reply =
				reinterpret_cast<const MSG_DBSendItem *>(frame);

			std::printf("online-item index=%d\n", reply->Item.sIndex);
			std::fflush(stdout);

			if (action_ == "hold-online")
				Finish(kSuccess, true);
		}
		break;

		default:
			break;
		}
	}

	void PrintCargo()
	{
		std::printf("coin=%d\n", loginCoin_);

		for (int i = 0; i < MAX_CARGO; ++i)
		{
			if (loginCargo_[i].sIndex != 0)
				std::printf("cargo=%d index=%d\n", i,
					loginCargo_[i].sIndex);
		}
	}

	asio::io_context &context_;
	std::string action_;
	std::vector<std::string> args_;
	asio::steady_timer timer_;
	std::shared_ptr<net::Connector> connector_;
	std::shared_ptr<net::Session> session_;
	net::Connection connection_;

	bool connected_ = false;
	bool loggedIn_ = false;
	bool secureDone_ = false;
	bool finished_ = false;
	int outcome_ = kNoReply;
	int playerId_ = 1;

	STRUCT_ITEM loginCargo_[MAX_CARGO] = {};
	int loginCoin_ = 0;
	char loginNames_[MOB_PER_ACCOUNT][NAME_LENGTH] = {};
};

/*
 * NP admin-side probe. Logs in with the challenge/response handshake and then
 * issues one admin request.
 */
class AdminProbe
{
public:
	AdminProbe(asio::io_context &context, std::string action,
		std::vector<std::string> args)
		: context_(context)
		, action_(std::move(action))
		, args_(std::move(args))
		, timer_(context)
	{
	}

	void Start(const std::string &host, int port)
	{
		connector_ = std::make_shared<net::Connector>(context_);

		connector_->Connect(host, static_cast<unsigned short>(port), "0.0.0.0",
			true,
			[this](asio::ip::tcp::socket socket)
			{
				connected_ = true;

				session_ = std::make_shared<net::Session>(
					context_, std::move(socket), net::SessionMode::Framed,
					false);
				connection_.Attach(session_);

				session_->SetFrameHandler(
					[this](std::uint8_t *frame, std::size_t size)
					{
						OnFrame(frame, size);
					});

				session_->SetCloseHandler(
					[this]()
					{
						if (!finished_)
						{
							std::printf("result=closed\n");
							Finish(kRefused);
						}
					});

				session_->SetErrorHandler(
					[](const char *reason)
					{
						std::printf("session error: %s\n",
							reason != nullptr ? reason : "");
					});

				session_->Start();
			},
			[this](const std::string &error)
			{
				std::printf("connect error: %s\n", error.c_str());
				connected_ = false;
				Finish(kConnectFailed);
			});
	}

	void ArmTimeout(int seconds)
	{
		timer_.expires_after(std::chrono::seconds(seconds));
		timer_.async_wait(
			[this](const asio::error_code &error)
			{
				if (!error && !finished_)
				{
					std::printf("result=timeout\n");
					Finish(kNoReply);
				}
			});
	}

	int Outcome() const { return outcome_; }
	bool Connected() const { return connected_; }

	void Finish(int outcome)
	{
		if (finished_)
			return;

		finished_ = true;
		outcome_ = outcome;

		timer_.cancel();
		timer_.expires_after(std::chrono::milliseconds(200));
		timer_.async_wait([this](const asio::error_code &) { context_.stop(); });
	}

private:
	void OnFrame(std::uint8_t *frame, std::size_t size)
	{
		const net::HeaderFields fields = net::ParseHeader(frame);

		(void)size;

		if (fields.type == _MSG_NPReqIDPASS)
		{
			const MSG_NPIDPASS *challenge =
				reinterpret_cast<const MSG_NPIDPASS *>(frame);

			SendLogin(challenge->Encode1, challenge->Encode2);
			SendOperation();
			return;
		}

		if (fields.type == _MSG_NPAccountInfo)
		{
			const MSG_NPAccountInfo *reply =
				reinterpret_cast<const MSG_NPAccountInfo *>(frame);

			PrintAccount(*reply);

			if (saveStage_ == 1)
			{
				MSG_NPAccountInfo request = *reply;
				request.Type = _MSG_NPReqSaveAccount;
				request.Size = sizeof(request);
				request.ID = 0;
				request.account.Coin = std::atoi(args_[3].c_str());

				saveStage_ = 2;
				connection_.SendOneMessage(
					reinterpret_cast<char *>(&request), sizeof(request));
				return;
			}

			if (action_ == "admin-disable")
			{
				Finish(reply->State == 1 ? kSuccess : kRefused);
				return;
			}

			Finish(kSuccess);
			return;
		}

		if (fields.type == _MSG_NPNotice)
		{
			const MSG_NPNotice *notice =
				reinterpret_cast<const MSG_NPNotice *>(frame);
			std::printf("notice=%s\n", notice->String);

			if (saveStage_ == 2)
				Finish(kSuccess);
			return;
		}

		if (fields.type == _MSG_NPState)
		{
			const MSG_STANDARDPARM *state =
				reinterpret_cast<const MSG_STANDARDPARM *>(frame);
			std::printf("result=state parm=%d\n", state->Parm);
			Finish(state->Parm == 0 ? kSuccess : kRefused);
			return;
		}

		if (fields.type == _MSG_NPNotFound)
		{
			std::printf("result=not-found\n");
			Finish(kRefused);
			return;
		}
	}

	void SendLogin(int encode1, int encode2)
	{
		MSG_NPIDPASS message;
		std::memset(&message, 0, sizeof(message));
		message.Type = _MSG_NPIDPASS;
		message.Size = sizeof(message);
		message.ID = 0;
		SetText(message.Account, sizeof(message.Account), args_[0]);
		SetText(message.Pass, sizeof(message.Pass), args_[1]);
		message.Encode1 = encode1;
		message.Encode2 = encode2;

		connection_.SendOneMessage(reinterpret_cast<char *>(&message),
			sizeof(message));
	}

	void SendOperation()
	{
		if (action_ == "admin-request" || action_ == "admin-save")
		{
			SendAccountRequest(args_[2]);
			if (action_ == "admin-save")
				saveStage_ = 1;
			return;
		}

		if (action_ == "admin-donate")
		{
			SendDonate(args_[2], std::atoi(args_[3].c_str()));
			SendAccountRequest(args_[2]);
			return;
		}

		if (action_ == "admin-disable")
		{
			MSG_NPEnable message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_NPDisable;
			message.Size = sizeof(message);
			message.ID = 0;
			SetText(message.AccountName, sizeof(message.AccountName), args_[2]);
			message.Year = std::atoi(args_[3].c_str());
			message.YearDay = std::atoi(args_[4].c_str());

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		if (action_ == "admin-enable")
		{
			MSG_NPEnable message;
			std::memset(&message, 0, sizeof(message));
			message.Type = _MSG_NPEnable;
			message.Size = sizeof(message);
			message.ID = 0;
			SetText(message.AccountName, sizeof(message.AccountName), args_[2]);

			connection_.SendOneMessage(reinterpret_cast<char *>(&message),
				sizeof(message));
			return;
		}

		std::printf("result=unknown-admin-action\n");
		Finish(kUsage);
	}

	void SendAccountRequest(const std::string &target)
	{
		MSG_NPReqAccount message;
		std::memset(&message, 0, sizeof(message));
		message.Type = _MSG_NPReqAccount;
		message.Size = sizeof(message);
		message.ID = 0;
		SetText(message.Account, sizeof(message.Account), target);

		connection_.SendOneMessage(reinterpret_cast<char *>(&message),
			sizeof(message));
	}

	void SendDonate(const std::string &target, int amount)
	{
		MSG_NPDonate message;
		std::memset(&message, 0, sizeof(message));
		message.Type = _MSG_NPDonate;
		message.Size = sizeof(message);
		message.ID = 0;
		SetText(message.AccountName, sizeof(message.AccountName), target);
		message.Donate = amount;

		connection_.SendOneMessage(reinterpret_cast<char *>(&message),
			sizeof(message));
	}

	void PrintAccount(const MSG_NPAccountInfo &reply)
	{
		int passwordBytes = 0;

		for (unsigned char byte : reply.account.Info.AccountPass)
		{
			if (byte != 0)
				++passwordBytes;
		}

		std::printf(
			"account=%s state=%d session=%d passwordbytes=%d coin=%d donate=%d\n",
			reply.account.Info.AccountName, reply.State, reply.Session,
			passwordBytes, reply.account.Coin, reply.account.Donate);
	}

	asio::io_context &context_;
	std::string action_;
	std::vector<std::string> args_;
	asio::steady_timer timer_;
	std::shared_ptr<net::Connector> connector_;
	std::shared_ptr<net::Session> session_;
	net::Connection connection_;

	bool connected_ = false;
	bool finished_ = false;
	int outcome_ = kNoReply;
	int saveStage_ = 0;
};

/*
 * Stand-in redirect server: accepts the DBSrv admin-client link, reads the
 * forwarded character and replies with result 0 so the source slot is cleared.
 */
int RunRedirect(int port)
{
	asio::io_context context;
	std::shared_ptr<net::Acceptor> acceptor =
		std::make_shared<net::Acceptor>(context);
	net::Connection connection;
	std::shared_ptr<net::Session> session;
	asio::steady_timer timer(context);
	int outcome = kNoReply;
	bool finished = false;

	std::string error;

	if (!acceptor->Listen("127.0.0.1", static_cast<unsigned short>(port), error))
	{
		std::printf("redirect listen error: %s\n", error.c_str());
		return kConnectFailed;
	}

	auto finish = [&](int result)
	{
		if (finished)
			return;

		finished = true;
		outcome = result;
		timer.cancel();
		timer.expires_after(std::chrono::milliseconds(300));
		timer.async_wait([&](const asio::error_code &) { context.stop(); });
	};

	acceptor->Start(
		[&](asio::ip::tcp::socket socket, const std::string &peer)
		{
			std::printf("redirect accepted %s\n", peer.c_str());
			std::fflush(stdout);

			session = std::make_shared<net::Session>(
				context, std::move(socket), net::SessionMode::Framed, true);
			connection.Attach(session);

			session->SetFrameHandler(
				[&](std::uint8_t *frame, std::size_t)
				{
					const net::HeaderFields fields = net::ParseHeader(frame);

					std::printf("redirect frame type=%d\n", fields.type);
					std::fflush(stdout);

					if (fields.type != _MSG_NPCreateCharacter)
						return;

					const MSG_NPCreateCharacter *request =
						reinterpret_cast<const MSG_NPCreateCharacter *>(frame);

					MSG_NPCreateCharacter_Reply reply;
					std::memset(&reply, 0, sizeof(reply));
					reply.Type = _MSG_NPCreateCharacter_Reply;
					reply.Size = sizeof(reply);
					reply.ID = request->ID;
					reply.Slot = request->Slot;
					reply.Result = 0;
					SetText(reply.Account, sizeof(reply.Account),
						std::string(request->Account,
							strnlen(request->Account, sizeof(request->Account))));
					SetText(reply.Name, sizeof(reply.Name),
						std::string(request->Mob.MobName,
							strnlen(request->Mob.MobName,
								sizeof(request->Mob.MobName))));

					std::printf("redirect replied result=0 account=%s slot=%d\n",
						reply.Account, reply.Slot);
					std::fflush(stdout);

					connection.SendOneMessage(
						reinterpret_cast<char *>(&reply), sizeof(reply));

					finish(kSuccess);
				});

			session->SetErrorHandler(
				[](const char *reason)
				{
					std::printf("redirect session error: %s\n",
						reason != nullptr ? reason : "");
				});

			session->Start();
		},
		[&](const std::string &acceptError)
		{
			std::printf("redirect accept error: %s\n", acceptError.c_str());
			finish(kConnectFailed);
		});

	timer.expires_after(std::chrono::seconds(20));
	timer.async_wait(
		[&](const asio::error_code &timerError)
		{
			if (!timerError && !finished)
			{
				std::printf("redirect timeout\n");
				finish(kNoReply);
			}
		});

	std::printf("redirect listening on %d\n", port);
	std::fflush(stdout);

	try
	{
		context.run();
	}
	catch (const std::exception &exception)
	{
		std::printf("redirect exception: %s\n", exception.what());
		std::fflush(stdout);
		throw;
	}

	return outcome;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr,
			"usage: db_path_probe <action> ... (see the file header)\n");
		return kUsage;
	}

	const std::string action = argv[1];

	if (action == "redirect")
	{
		if (argc < 3)
		{
			std::fprintf(stderr, "usage: db_path_probe redirect <port>\n");
			return kUsage;
		}

		try
		{
			return RunRedirect(std::atoi(argv[2]));
		}
		catch (const std::exception &exception)
		{
			std::fprintf(stderr, "redirect failed: %s\n", exception.what());
			return kConnectFailed;
		}
	}

	const bool admin = action.rfind("admin-", 0) == 0;

	// Every action carries <host> <port> after the action name.
	if (argc < 4)
	{
		std::fprintf(stderr, "usage: db_path_probe %s <host> <port> ...\n",
			action.c_str());
		return kUsage;
	}

	const std::string host = argv[2];
	const int port = std::atoi(argv[3]);

	std::vector<std::string> args;

	for (int i = 4; i < argc; ++i)
		args.push_back(argv[i]);

	if (admin)
	{
		const std::size_t needed = action == "admin-donate" ? 4 : 3;

		if (args.size() < needed)
		{
			std::fprintf(stderr,
				"admin actions need <admin> <admin-password> <target>%s\n",
				action == "admin-donate" ? " <amount>" : "");
			return kUsage;
		}

		asio::io_context context;
		AdminProbe probe(context, action, args);

		probe.Start(host, port);
		probe.ArmTimeout(10);

		context.run();

		std::printf("done connected=%d outcome=%d\n",
			probe.Connected() ? 1 : 0, probe.Outcome());

		return probe.Outcome();
	}

	if (args.size() < 1 || (action != "info" && args.size() < 2)
		|| (action == "hold-online" && args.size() < 3))
	{
		std::fprintf(stderr,
			"game actions need <account> <password>\n");
		return kUsage;
	}

	asio::io_context context;
	GameProbe probe(context, action, args);

	probe.Start(host, port);
	probe.ArmTimeout(action == "info" ? 6 : (action == "hold-online" ? 25 : 10));

	context.run();

	std::printf("done connected=%d outcome=%d\n",
		probe.Connected() ? 1 : 0, probe.Outcome());

	return probe.Outcome();
}
