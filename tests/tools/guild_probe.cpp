/*
 * Protocol probe for DBSrv guild-state snapshots and updates.
 *
 * It plays the game-server side of the DB link so the snapshot/ready/update/ack
 * path and the restart behaviour can be tested without a game client.
 *
 * usage:
 *   guild_probe get <host> <port> <server> <counter> <charge0> <tax0>
 *   guild_probe set <host> <port> <server> <counter> <charge0> <tax0>
 *
 * Exit codes: 0 expected result, 3 mismatch, 4 no reply, 5 connect failure,
 * 64 usage error.
 */

#include "../../Code/Basedef.h"
#include "../../Code/net/Connection.h"
#include "../../Code/net/Connector.h"
#include "../../Code/net/Session.h"

#include <asio.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

namespace
{

const int kSuccess = 0;
const int kMismatch = 3;
const int kNoReply = 4;
const int kConnectFailed = 5;
const int kUsage = 64;

class Probe
{
public:
	Probe(asio::io_context &context, std::string action, int server,
		int counter, int charge, int tax)
		: context_(context)
		, action_(std::move(action))
		, server_(server)
		, counter_(counter)
		, charge_(charge)
		, tax_(tax)
		, timer_(context)
	{
		std::memset(&snapshot_, 0, sizeof(snapshot_));
	}

	bool Start(const std::string &host, int port)
	{
		connector_ = std::make_shared<net::Connector>(context_);

		connector_->Connect(host, static_cast<unsigned short>(port), "0.0.0.0",
			true,
			[this](asio::ip::tcp::socket socket)
			{
				session_ = std::make_shared<net::Session>(
					context_, std::move(socket), net::SessionMode::Framed, false);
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
							Finish(kNoReply);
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
				Finish(kConnectFailed);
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
					Finish(kNoReply);
				}
			});
	}

	int Outcome() const { return outcome_; }

private:
	void SendMutation()
	{
		const int guild = server_ * MAX_GUILD + 1;

		MSG_GuildInfo info;
		std::memset(&info, 0, sizeof(info));
		info.Type = _MSG_GuildInfo;
		info.Size = sizeof(info);
		info.ID = 0;
		info.Guild = guild;
		info.GuildInfo.Fame = 10;
		info.GuildInfo.Clan = 1;
		info.GuildInfo.Citizen = 1;
		connection_.SendOneMessage(reinterpret_cast<char *>(&info),
			sizeof(info));

		MSG_GuildName name;
		std::memset(&name, 0, sizeof(name));
		name.Type = _MSG_GuildName;
		name.Size = sizeof(name);
		name.ID = 0;
		name.Group = 0;
		name.Server = server_;
		name.Guild = guild;
		std::strncpy(name.Name, "PROBE", sizeof(name.Name) - 1);
		connection_.SendOneMessage(reinterpret_cast<char *>(&name),
			sizeof(name));

		MSG_GuildStateUpdate update;
		std::memset(&update, 0, sizeof(update));
		update.Type = _MSG_GuildStateUpdate;
		update.Size = sizeof(update);
		update.ID = 0;
		update.Group = 0;
		update.Server = server_;
		update.Revision = snapshot_.Revision + 1;
		update.GuildCounter = counter_;

		for (int zone = 0; zone < MAX_GUILDZONE; ++zone)
		{
			update.ChargeGuild[zone] = snapshot_.ChargeGuild[zone];
			update.ChallengeGuild[zone] = snapshot_.ChallengeGuild[zone];
			update.CityTax[zone] = snapshot_.CityTax[zone];
			update.Clan[zone] = snapshot_.Clan[zone];
			update.Victory[zone] = snapshot_.Victory[zone];
			update.ChallengeMoney[zone] = snapshot_.ChallengeMoney[zone];
		}

		update.ChargeGuild[0] = charge_;
		update.CityTax[0] = tax_;
		update.ChallengeGuild[0] = guild;
		update.ChallengeMoney[0] = 100;

		std::memcpy(update.ChargedGuildList, snapshot_.ChargedGuildList,
			sizeof(update.ChargedGuildList));

		connection_.SendOneMessage(reinterpret_cast<char *>(&update),
			sizeof(update));
	}

	void VerifySnapshot()
	{
		const int guild = server_ * MAX_GUILD + 1;
		bool ok = snapshotReceived_ && readyResult_ == 0;

		ok = ok && snapshot_.Group == 0 && snapshot_.Server == server_;
		ok = ok && snapshot_.GuildCounter == counter_;
		ok = ok && snapshot_.ChargeGuild[0] == charge_;
		ok = ok && snapshot_.CityTax[0] == tax_;
		ok = ok && snapshot_.ChallengeGuild[0] == guild;
		ok = ok && snapshot_.ChallengeMoney[0] == 100;
		ok = ok && guildInfoFame_ == 10;
		ok = ok && guildName_ == "PROBE";

		std::printf(
			"snapshot group=%d server=%d revision=%lld counter=%d charge0=%d "
			"tax0=%d challenge0=%d money0=%d fame=%d name=%s\n",
			snapshot_.Group, snapshot_.Server, snapshot_.Revision,
			snapshot_.GuildCounter, snapshot_.ChargeGuild[0],
			snapshot_.CityTax[0], snapshot_.ChallengeGuild[0],
			snapshot_.ChallengeMoney[0], guildInfoFame_, guildName_.c_str());

		Finish(ok ? kSuccess : kMismatch);
	}

	void OnFrame(std::uint8_t *frame, std::size_t)
	{
		MSG_STANDARD *standard = reinterpret_cast<MSG_STANDARD *>(frame);

		switch (standard->Type)
		{
		case _MSG_GuildStateSnapshot:
		{
			MSG_GuildStateSnapshot *message =
				reinterpret_cast<MSG_GuildStateSnapshot *>(frame);
			snapshot_ = *message;
			snapshotReceived_ = true;
		} break;

		case _MSG_GuildInfo:
		{
			MSG_GuildInfo *message = reinterpret_cast<MSG_GuildInfo *>(frame);

			if (message->Guild == server_ * MAX_GUILD + 1)
				guildInfoFame_ = message->GuildInfo.Fame;
		} break;

		case _MSG_GuildName:
		{
			MSG_GuildName *message = reinterpret_cast<MSG_GuildName *>(frame);

			if (message->Guild == server_ * MAX_GUILD + 1)
			{
				char name[GUILDNAME_LENGTH];
				std::memset(name, 0, sizeof(name));
				std::strncpy(name, message->Name, sizeof(name) - 1);
				guildName_ = name;
			}
		} break;

		case _MSG_GuildStateReady:
		{
			MSG_GuildStateReady *message =
				reinterpret_cast<MSG_GuildStateReady *>(frame);

			readyResult_ = message->Result;

			if (message->Result != 0)
			{
				std::printf("guild state unavailable\n");
				Finish(kMismatch);
				return;
			}

			if (action_ == "set")
				SendMutation();
			else
				VerifySnapshot();
		} break;

		case _MSG_GuildStateAck:
		{
			MSG_GuildStateAck *message =
				reinterpret_cast<MSG_GuildStateAck *>(frame);

			if (message->Result != 0)
			{
				std::printf("ack result=%d stored=%lld\n", message->Result,
					message->StoredRevision);
				Finish(kMismatch);
				return;
			}

			std::printf("ack revision=%lld\n", message->Revision);
			Finish(kSuccess);
		} break;

		default:
			break;
		}
	}

	void Finish(int outcome)
	{
		if (finished_)
			return;

		finished_ = true;
		outcome_ = outcome;

		timer_.cancel();
		timer_.expires_after(std::chrono::milliseconds(300));
		timer_.async_wait([this](const asio::error_code &) { context_.stop(); });
	}

	asio::io_context &context_;
	std::string action_;
	int server_ = 0;
	int counter_ = 0;
	int charge_ = 0;
	int tax_ = 0;

	asio::steady_timer timer_;
	std::shared_ptr<net::Connector> connector_;
	std::shared_ptr<net::Session> session_;
	net::Connection connection_;

	MSG_GuildStateSnapshot snapshot_;
	bool snapshotReceived_ = false;
	int readyResult_ = -1;
	int guildInfoFame_ = 0;
	std::string guildName_;
	bool finished_ = false;
	int outcome_ = kNoReply;
};

} // namespace

int main(int argc, char **argv)
{
	if (argc < 8)
	{
		std::printf(
			"usage: guild_probe get|set <host> <port> <server> <counter> "
			"<charge0> <tax0>\n");
		return kUsage;
	}

	const std::string action = argv[1];

	if (action != "get" && action != "set")
		return kUsage;

	asio::io_context context;
	Probe probe(context, action, std::atoi(argv[4]), std::atoi(argv[5]),
		std::atoi(argv[6]), std::atoi(argv[7]));

	probe.Start(argv[2], std::atoi(argv[3]));
	probe.ArmTimeout(15);
	context.run();

	return probe.Outcome();
}
