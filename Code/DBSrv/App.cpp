/*
 * Headless DBSrv host.
 *
 * Owns the asio runtime, listeners, redirect connector, slot attachment and
 * shutdown. The protocol handlers remain in Server.cpp / CFileDB.cpp.
 */

#include "Server.h"
#include "CUser.h"
#include "CRanking.h"
#include "GuildState.h"

#include "../host/Runtime.h"
#include "../net/Acceptor.h"
#include "../net/Connector.h"
#include "../net/LocalAddress.h"
#include "../net/Session.h"
#include "../platform/Diagnostics.h"
#include "../platform/Path.h"
#include "Version.h"
#include "../storage/StorageConfig.h"
#include "../config/RuntimeSettings.h"
#include "../config/Settings.h"
#include "../content/ContentRuntime.h"
#include "../content/LegacyApply.h"
#include "../content/Packs.h"

#include <asio.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#ifdef _WIN32
#endif

net::Connection AdminClient;

static std::shared_ptr<net::Acceptor> ListenSocket;
static std::shared_ptr<net::Acceptor> AdminSocket;
static std::unique_ptr<host::Runtime> g_runtime;
static std::shared_ptr<net::Connector> g_adminConnector;
static config::Settings g_settings;

namespace
{

bool HasFlag(int argc, char **argv, const char *flag)
{
	for (int i = 1; i < argc; ++i)
	{
		if (strcmp(argv[i], flag) == 0)
			return true;
	}

	return false;
}

// Value of `--root <dir>`, or an empty string when the option is absent.
std::string RootOption(int argc, char **argv)
{
	for (int i = 1; i + 1 < argc; ++i)
	{
		if (strcmp(argv[i], "--root") == 0)
			return argv[i + 1];
	}

	return {};
}

int CheckSettings()
{
	const config::LoadResult result = config::Load(
		platform::RootPath("settings.toml"), config::ProcessEnvironment(),
		config::ProcessKind::DbServer);

	if (!result.ok)
	{
		std::fprintf(stderr, "%s\n", result.error.c_str());
		return EXIT_FAILURE;
	}

	std::printf("settings.toml: valid\n");
	return EXIT_SUCCESS;
}

int CheckContent()
{
	const config::LoadResult loaded = config::Load(
		platform::RootPath("settings.toml"), config::ProcessEnvironment(),
		config::ProcessKind::DbServer);

	if (!loaded.ok)
	{
		std::fprintf(stderr, "%s\n", loaded.error.c_str());
		return EXIT_FAILURE;
	}

	std::string error;

	if (!content::Load(loaded.settings, content::Process::DbServer, &error))
	{
		std::fprintf(stderr, "%s\n", error.c_str());
		return EXIT_FAILURE;
	}

	std::printf("content: valid (%s)\n", content::VersionText().c_str());
	return EXIT_SUCCESS;
}

void PlatformDiagnosticSink(const char *line)
{
	char buffer[1024];
	strncpy(buffer, line != NULL ? line : "", sizeof(buffer) - 1);
	buffer[sizeof(buffer) - 1] = '\0';

	char systemTag[] = "-system";
	Log(buffer, systemTag, 0);
}

void PlatformStatusSink(const char *line)
{
	// Echo the status/log line to the console only when one is attached (or
	// the test harness forces it), matching the headless TMSrv host.
	bool attached = platform::StandardOutputIsTerminal();

	const char *force = std::getenv("W2PP_FORCE_CONSOLE");

	if (force != nullptr && force[0] != '\0' && force[0] != '0')
		attached = true;

	if (!attached)
		return;

	std::fputs(line != NULL ? line : "", stdout);
	std::fputc('\n', stdout);
	std::fflush(stdout);
}

unsigned int PeerIp(const std::string &peer)
{
	asio::error_code ec;
	const asio::ip::address address = asio::ip::make_address(peer, ec);

	if (ec || !address.is_v4())
		return 0;

	const asio::ip::address_v4::bytes_type bytes = address.to_v4().to_bytes();
	return static_cast<unsigned int>(bytes[0]) |
	       (static_cast<unsigned int>(bytes[1]) << 8) |
	       (static_cast<unsigned int>(bytes[2]) << 16) |
	       (static_cast<unsigned int>(bytes[3]) << 24);
}

bool LoadBaseMobSet()
{
	const content::Snapshot &snapshot = content::Current();

	if (!snapshot.has_base_mobs)
	{
		platform::ReportFatal("content has no base_mobs pack", "BOOTING ERROR");
		return false;
	}

	for (int index = 0; index < MAX_CLASS; ++index)
	{
		const content::BaseMobEntry *entry
			= content::FindBaseMob(snapshot, index);

		if (entry == nullptr)
		{
			platform::ReportFatal(
				("base_mobs pack has no class " + std::to_string(index)).c_str(),
				"BOOTING ERROR");
			return false;
		}

		content::ApplyMobSpec(entry->mob, &g_pBaseSet[index]);
		g_pBaseSet[index].BaseScore = g_pBaseSet[index].CurrentScore;
	}

	return true;
}

void AcceptGameConnection(asio::ip::tcp::socket socket, const std::string &peer)
{
	const unsigned int ip = PeerIp(peer);
	const unsigned char *cIP = reinterpret_cast<const unsigned char *>(&ip);

	char sIP[64];
	snprintf(sIP, sizeof(sIP), "%u.%u.%u.%u", cIP[0], cIP[1], cIP[2], cIP[3]);

	int user = -1;

	for (int i = 0; i < MAX_SERVER; ++i)
	{
		if (pUser[i].IP == ip && ip != 0)
		{
			user = i;
			break;
		}
	}

	if (user == -1)
	{
		int i = 1;

		for (; i < MAX_SERVERNUMBER; ++i)
		{
			if (!strcmp(g_pServerList[ServerIndex][i], sIP))
				break;
		}

		if (i == MAX_SERVERNUMBER)
		{
			char temp[256];
			snprintf(temp, sizeof(temp), "err accept request from  %s", sIP);
			Log(temp, "-system", 0);
			return;
		}

		user = i - 1;
	}
	else if (pUser[user].Mode != USER_EMPTY)
	{
		char temp[256];
		snprintf(temp, sizeof(temp), "err accept no previous slot %d", user);
		Log(temp, "-system", 0);

		pUser[user].cSock.CloseSocket();
		pUser[user].Mode = USER_EMPTY;
		return;
	}

	if (user < 0 || user >= MAX_SERVER)
	{
		Log("err accept no empty", "-system", 0);
		return;
	}

	if (!(cIP[0] == LocalIP[0] && cIP[1] == LocalIP[1] && cIP[2] == LocalIP[2]))
	{
		char temp[256];
		snprintf(temp, sizeof(temp),
			"err,accept outer ethernet IP: %u.%u.%u.%u",
			cIP[0], cIP[1], cIP[2], cIP[3]);
		Log(temp, "-system", 0);
		return;
	}

	pUser[user].IP = ip;
	pUser[user].Mode = USER_ACCEPT;

	std::shared_ptr<net::Session> session = std::make_shared<net::Session>(
		g_runtime->Context(), std::move(socket), net::SessionMode::Framed, true);

	pUser[user].cSock.Attach(session);
	const std::uint64_t generation = session->Generation();

	session->SetFrameHandler(
		[user, generation](std::uint8_t *frame, std::size_t)
		{
			if (pUser[user].cSock.Generation() != generation)
				return;

			CurrentTime = platform::MonotonicMs();
			ProcessClientMessage(user, reinterpret_cast<char *>(frame));
		});

	session->SetCloseHandler(
		[user, generation]()
		{
			if (pUser[user].cSock.Generation() != generation)
				return;

			pUser[user].cSock.Detach();
			pUser[user].Mode = USER_EMPTY;
		});

	session->SetErrorHandler(
		[user](const char *reason)
		{
			char temp[256];
			snprintf(temp, sizeof(temp), "err,game link %d: %s", user,
				reason != nullptr ? reason : "");
			Log(temp, "-system", 0);
		});

	session->Start();

	cFileDB.SendDBSignalParm3(user, 0, _MSG_DBSetIndex, ServerIndex, Sapphire, user);

	guildstate::SendSnapshot(user);

	if (TransperCharacter)
		cFileDB.SendDBSignalParm2(user, 0, _MSG_TransperCharacter, 0, 0);
}

void AcceptAdminConnection(asio::ip::tcp::socket socket, const std::string &peer)
{
	const unsigned int ip = PeerIp(peer);
	const unsigned char *cIP = reinterpret_cast<const unsigned char *>(&ip);

	int user = -1;

	for (int i = 0; i < MAX_ADMIN; ++i)
	{
		if (pAdmin[i].IP == ip && ip != 0)
		{
			user = i;
			break;
		}
	}

	if (user == -1)
	{
		for (int i = 0; i < MAX_ADMIN; ++i)
		{
			if (pAdminIP[i] != 0 && pAdminIP[i] == ip)
			{
				user = i;
				break;
			}
		}
	}

	if (user < 0)
	{
		char temp[256];
		snprintf(temp, sizeof(temp),
			"err, acceptadmin request accept from  %u.%u.%u.%u",
			cIP[0], cIP[1], cIP[2], cIP[3]);
		Log(temp, "-system", 0);
		return;
	}

	if (pAdmin[user].Mode != USER_EMPTY)
	{
		char temp[256];
		snprintf(temp, sizeof(temp),
			"err, acceptadmin not empty previous slot %d", user);
		Log(temp, "-system", 0);

		pAdmin[user].cSock.CloseSocket();
		pAdmin[user].Mode = USER_EMPTY;
		return;
	}

	pAdmin[user].Level = -1;
	pAdmin[user].DisableID = 0;
	pAdmin[user].IP = ip;
	pAdmin[user].Mode = USER_ACCEPT;
	pAdmin[user].Name[0] = 0;

	std::shared_ptr<net::Session> session = std::make_shared<net::Session>(
		g_runtime->Context(), std::move(socket), net::SessionMode::Framed, true);

	pAdmin[user].cSock.Attach(session);
	const std::uint64_t generation = session->Generation();

	session->SetFrameHandler(
		[user, generation](std::uint8_t *frame, std::size_t)
		{
			if (pAdmin[user].cSock.Generation() != generation)
				return;

			CurrentTime = platform::MonotonicMs();

			if (ProcessAdminMessage(user, reinterpret_cast<char *>(frame)) == false)
			{
				pAdmin[user].cSock.CloseSocket();
				pAdmin[user].Mode = USER_EMPTY;
				pAdmin[user].Name[0] = 0;
			}
		});

	session->SetCloseHandler(
		[user, generation]()
		{
			if (pAdmin[user].cSock.Generation() != generation)
				return;

			pAdmin[user].cSock.Detach();
			pAdmin[user].Mode = USER_EMPTY;
			pAdmin[user].Name[0] = 0;
		});

	session->SetErrorHandler(
		[user](const char *reason)
		{
			char temp[256];
			snprintf(temp, sizeof(temp), "err,admin link %d: %s", user,
				reason != nullptr ? reason : "");
			Log(temp, "-system", 0);
		});

	session->Start();

	pAdmin[user].Encode1 = rand() % 10000;
	pAdmin[user].Encode2 = rand() % 10000;

	MSG_NPIDPASS message;
	memset(&message, 0, sizeof(message));

	message.Type = _MSG_NPReqIDPASS;
	message.Size = sizeof(MSG_NPIDPASS);
	message.ID = 0;
	message.Encode1 = pAdmin[user].Encode1;
	message.Encode2 = pAdmin[user].Encode2;

	pAdmin[user].cSock.SendOneMessage(
		reinterpret_cast<char *>(&message), sizeof(MSG_NPIDPASS));
}

void ConnectRedirect()
{
	const config::RedirectSettings &redirect = g_settings.dbsrv.redirect;

	if (!redirect.enabled)
		return;

	std::strncpy(adminclientid, redirect.client_id.c_str(),
		sizeof(adminclientid) - 1);
	adminclientid[sizeof(adminclientid) - 1] = 0;

	std::strncpy(adminclientpass, redirect.password.c_str(),
		sizeof(adminclientpass) - 1);
	adminclientpass[sizeof(adminclientpass) - 1] = 0;

	g_adminConnector = std::make_shared<net::Connector>(g_runtime->Context());

	g_adminConnector->Connect(
		redirect.host, static_cast<unsigned short>(redirect.port), "0.0.0.0", true,
		[](asio::ip::tcp::socket socket)
		{
			std::shared_ptr<net::Session> session = std::make_shared<net::Session>(
				g_runtime->Context(), std::move(socket),
				net::SessionMode::Framed, false);

			AdminClient.Attach(session);

			session->SetFrameHandler(
				[](std::uint8_t *frame, std::size_t)
				{
					ProcessAdminClientMessage(reinterpret_cast<char *>(frame));
				});

			session->SetCloseHandler(
				[]()
				{
					Log("adminclient closed", "-system", 0);
					AdminClient.Detach();
				});

			session->SetErrorHandler(
				[](const char *reason)
				{
					char temp[256];
					snprintf(temp, sizeof(temp), "err,adminclient: %s",
						reason != nullptr ? reason : "");
					Log(temp, "-system", 0);
				});

			session->Start();

			TransperCharacter = 1;
			Log("sys redirection server connected", "-system", 0);
		},
		[](const std::string &error)
		{
			char temp[256];
			snprintf(temp, sizeof(temp), "err,redirection connect: %s",
				error.c_str());
			Log(temp, "-system", 0);
		});
}

bool ReloadSecuritySettings()
{
	config::LoadResult loaded = config::Load(
		platform::RootPath("settings.toml"), config::ProcessEnvironment(),
		config::ProcessKind::DbServer);

	if (!loaded.ok)
	{
		Log(loaded.error, "-system", 0);
		return false;
	}

	// Only the admin allowlist is swapped; PostgreSQL, redirect, content and
	// gameplay values stay as they are until the next restart.
	ApplyAdminSettings(loaded.settings.dbsrv);
	g_settings.dbsrv.admin_ips = std::move(loaded.settings.dbsrv.admin_ips);
	return true;
}

void ConsoleCommand(const std::string &command)
{
	if (command == "status")
	{
		std::printf("%s", g_statusText.c_str());
		std::fflush(stdout);
	}
	else if (command == "reloadsecurity")
	{
		if (ReloadSecuritySettings())
			Log("security settings reloaded", "-system", 0);
	}
	else if (command == "readmobbase")
	{
		std::string error;

		if (!content::ReloadBaseMobs(&error))
		{
			Log(("err," + error).c_str(), "-system", 0);
		}
		else if (!LoadBaseMobSet())
		{
			Log("err,base mob reload failed", "-system", 0);
		}
		else
		{
			Log("reload mobbase", "-system", 0);
		}
	}
	else if (command.rfind("exportguildchamp ", 0) == 0)
	{
		std::string rest = command.substr(strlen("exportguildchamp "));
		std::string path = rest;
		int server = 0;

		const std::size_t space = rest.find_last_of(' ');

		if (space != std::string::npos)
		{
			const std::string tail = rest.substr(space + 1);

			if (!tail.empty()
				&& tail.find_first_not_of("0123456789") == std::string::npos)
			{
				server = std::atoi(tail.c_str());
				path = rest.substr(0, space);
			}
		}

		while (!path.empty() && (path.back() == ' ' || path.back() == '\t'))
			path.pop_back();

		std::string error;

		if (!guildstate::ExportGuildChamp(path, server, &error))
			Log(("err," + error).c_str(), "-system", 0);
		else
			Log(("sys,guild champ exported to " + path).c_str(), "-system", 0);
	}
	else if (command == "quit" || command == "exit")
	{
		g_runtime->RequestShutdown();
	}
	else
	{
		std::printf("commands: status, reloadsecurity, readmobbase, "
			"exportguildchamp <path> [server], quit\n");
		std::fflush(stdout);
	}
}

void Shutdown()
{
	if (ListenSocket)
		ListenSocket->Close();

	if (AdminSocket)
		AdminSocket->Close();

	for (int i = 0; i < MAX_SERVER; ++i)
	{
		if (pUser[i].cSock.IsOpen())
			pUser[i].cSock.CloseSocket();
	}

	for (int i = 0; i < MAX_ADMIN; ++i)
	{
		if (pAdmin[i].cSock.IsOpen())
			pAdmin[i].cSock.CloseSocket();
	}

	if (AdminClient.IsOpen())
		AdminClient.CloseSocket();

	guildstate::FlushPending();

	DayLog_ExpLog();
	DayLog_ItemLog();

	CloseLogs();
}

} // namespace

int main(int argc, char **argv)
{
	if (w2pp::PrintVersionIfRequested(argc, argv, "dbsrv"))
		return EXIT_SUCCESS;

	// One runtime root for the whole payload: the option wins, then the
	// environment, then the parent of the executable's directory (the installed
	// layout puts the binaries in <root>/bin).
	const platform::RootResult root =
		platform::ResolveRoot(RootOption(argc, argv));

	if (root.root.empty())
	{
		std::fprintf(stderr, "%s\n", root.error.c_str());
		return EXIT_FAILURE;
	}

	const std::string rootError = platform::SetWorkingDirectoryTo(root.root);

	if (!rootError.empty())
	{
		std::fprintf(stderr, "%s\n", rootError.c_str());
		return EXIT_FAILURE;
	}

	platform::SetCurrentRoot(root.root);

	if (HasFlag(argc, argv, "--check-settings"))
		return CheckSettings();

	if (HasFlag(argc, argv, "--check-content"))
		return CheckContent();

	BASE_InitializeBaseDef();

	StartLog();
	platform::SetDiagnosticSink(PlatformDiagnosticSink);
	platform::SetStatusSink(PlatformStatusSink);
	Log("start log", "-system", 0);

	memset(g_pGuildWar, 0, sizeof(g_pGuildWar));
	memset(g_pGuildAlly, 0, sizeof(g_pGuildAlly));

	{
		config::LoadResult loaded = config::Load(
			platform::RootPath("settings.toml"), config::ProcessEnvironment(),
			config::ProcessKind::DbServer);

		if (!loaded.ok)
		{
			platform::ReportFatal(loaded.error.c_str(), "SETTINGS ERROR");
			return EXIT_FAILURE;
		}

		g_settings = std::move(loaded.settings);
	}

	// The log policy comes from the document, so the sinks opened at boot are
	// reopened with the configured window and size cap.
	ApplyLogSettings(g_settings.logs);

	ApplyAdminSettings(g_settings.dbsrv);

	BASE_ApplyServerList(g_settings.server_list);

	{
		std::string contentError;

		if (!content::Load(g_settings, content::Process::DbServer, &contentError)
			|| !content::Apply(&contentError))
		{
			platform::ReportFatal(contentError.c_str(), "CONTENT ERROR");
			return EXIT_FAILURE;
		}

		Log(("sys," + content::VersionText()).c_str(), "-system", 0);
	}

	if (!LoadBaseMobSet())
		return EXIT_FAILURE;

	{
		config::RuntimeLoadResult runtime = config::LoadRuntime(
			platform::RootPath(config::RuntimeFileName(
				config::ProcessKind::DbServer)));

		if (!runtime.ok)
		{
			platform::ReportFatal(runtime.error.c_str(), "RUNTIME SETTINGS ERROR");
			return EXIT_FAILURE;
		}

		if (runtime.overrides.has_sapphire)
			Sapphire = runtime.overrides.sapphire;
	}

	{
		storage::StorageConfig storageConfig =
			storage::FromSettings(g_settings.dbsrv);
		std::string storageError;

		if (!cFileDB.InitStorage(storageConfig, &storageError))
		{
			platform::ReportFatal(storageError.c_str(), "DATABASE ERROR");
			return EXIT_FAILURE;
		}
	}

	rankingSystem.loadRanking();

	const std::vector<std::string> localAddresses = net::LocalIPv4Addresses();

	std::string matchedAddress;
	const int group = config::MatchServerGroup(g_settings.server_list,
		localAddresses, &matchedAddress);

	if (group < 0)
	{
		std::string message =
			"Can't get Server Group Index. Local addresses:";

		for (const std::string &address : localAddresses)
			message += " " + address;

		message += "; configured groups:";

		for (const config::ServerGroup &entry : g_settings.server_list.groups)
			message += " " + entry.address;

		platform::ReportFatal(message.c_str(), "BOOTING ERROR");
		return EXIT_FAILURE;
	}

	ServerIndex = group;
	sscanf(matchedAddress.c_str(), "%hhu.%hhu.%hhu.%hhu",
		&LocalIP[0], &LocalIP[1], &LocalIP[2], &LocalIP[3]);

	{
		std::string guildError;

		if (!guildstate::Initialize(cFileDB.GuildStore(), ServerIndex,
				&guildError))
		{
			platform::ReportFatal(guildError.c_str(), "GUILD STATE ERROR");
			return EXIT_FAILURE;
		}
	}

	g_runtime = std::make_unique<host::Runtime>();

	std::string listenError;

	ListenSocket = std::make_shared<net::Acceptor>(g_runtime->Context());

	if (!ListenSocket->Listen("0.0.0.0", DB_PORT, listenError))
	{
		platform::ReportFatal(listenError.c_str(), "DB listener");
		return EXIT_FAILURE;
	}

	ListenSocket->Start(
		AcceptGameConnection,
		[](const std::string &error)
		{
			char temp[256];
			snprintf(temp, sizeof(temp), "err,db accept: %s", error.c_str());
			Log(temp, "-system", 0);
		});

	AdminSocket = std::make_shared<net::Acceptor>(g_runtime->Context());

	if (!AdminSocket->Listen("0.0.0.0", ADMIN_PORT, listenError))
	{
		platform::ReportFatal(listenError.c_str(), "admin listener");
		return EXIT_FAILURE;
	}

	AdminSocket->Start(
		AcceptAdminConnection,
		[](const std::string &error)
		{
			char temp[256];
			snprintf(temp, sizeof(temp), "err,admin accept: %s", error.c_str());
			Log(temp, "-system", 0);
		});

	ConnectRedirect();

	g_runtime->ScheduleTick(
		std::chrono::milliseconds(1000),
		[]()
		{
			CurrentTime = platform::MonotonicMs();
			ProcessSecTimer();
		});

	g_runtime->SetShutdownHandler(Shutdown);
	g_runtime->StartSignals();
	g_runtime->StartConsole(ConsoleCommand);

	g_statusText = BuildStatusText();
	Log("db server listening", "-system", 0);

	g_runtime->Run();

	Shutdown();

	// Drop every reference that points into the io_context before destroying it.
	AdminClient.Detach();

	for (int i = 0; i < MAX_SERVER; ++i)
		pUser[i].cSock.Detach();

	for (int i = 0; i < MAX_ADMIN; ++i)
		pAdmin[i].cSock.Detach();

	ListenSocket.reset();
	AdminSocket.reset();
	g_adminConnector.reset();
	g_runtime.reset();

	return EXIT_SUCCESS;
}
