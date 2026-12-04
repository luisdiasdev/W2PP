/*
 * Repository tests for the database-backed admin mutations (tasks 1.3, 2.4,
 * 3.5): donation, item-grant queueing/delivery and rollback behavior.
 */

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <string>
#include <vector>

#include "Basedef.h"
#include "DbTestSupport.h"
#include "storage/AccountRepository.h"
#include "storage/RecordCodec.h"

namespace
{

STRUCT_ACCOUNTFILE MakeAccount(const char *name, const char *password = "hunter2")
{
	STRUCT_ACCOUNTFILE file;
	std::memset(&file, 0, sizeof(file));

	std::strncpy(file.Info.AccountName, name, ACCOUNTNAME_LENGTH);
	std::strncpy(file.Info.AccountPass, password, ACCOUNTPASS_LENGTH);
	file.Info.NumericToken[0] = -1;
	std::strncpy(file.Info.RealName, "Grant Test", REALNAME_LENGTH);
	file.Info.SSN1 = 111;
	file.Info.SSN2 = 222;

	file.Coin = 10;
	file.Donate = 7;

	return file;
}

storage::AccountRepository MakeRepository(TestDatabase &test, int cost = 10)
{
	storage::StorageConfig config = test.Config();
	config.bcrypt_cost = cost;
	return storage::AccountRepository(test.Db(), config);
}

long long AccountId(TestDatabase &test, const char *name)
{
	std::vector<unsigned char> key = storage::NameKey(
		std::vector<unsigned char>(name, name + std::strlen(name)));

	storage::Result result = test.Db().ExecParams(
		"SELECT account_id FROM accounts WHERE name_key = $1",
		{storage::ParamBytes(key)}, true);

	REQUIRE(result.Ok());
	REQUIRE(result.Rows() == 1);
	return result.Int64(0, 0);
}

storage::ItemSlot Item(int index, int effect0 = 0, int effect1 = 0,
	int effect2 = 0)
{
	storage::ItemSlot item;
	item.index = index;
	item.effect[0] = effect0;
	item.effect[1] = effect1;
	item.effect[2] = effect2;
	return item;
}

int CargoRows(TestDatabase &test, long long accountId)
{
	storage::Result result = test.Db().ExecParams(
		"SELECT count(*) FROM account_cargo WHERE account_id = $1",
		{storage::ParamInt64(accountId)}, false);

	REQUIRE(result.Ok());
	return result.Int32(0, 0);
}

bool HasCargoItem(TestDatabase &test, long long accountId, int itemIndex)
{
	storage::Result result = test.Db().ExecParams(
		"SELECT count(*) FROM account_cargo "
		"WHERE account_id = $1 AND item_index = $2",
		{storage::ParamInt64(accountId), storage::ParamInt(itemIndex)}, false);

	REQUIRE(result.Ok());
	return result.Int32(0, 0) > 0;
}

int GrantState(TestDatabase &test, long long grantId)
{
	storage::Result result = test.Db().ExecParams(
		"SELECT state FROM item_grants WHERE grant_id = $1",
		{storage::ParamInt64(grantId)}, false);

	REQUIRE(result.Ok());
	REQUIRE(result.Rows() == 1);
	return result.Int32(0, 0);
}

std::string GrantNote(TestDatabase &test, long long grantId)
{
	storage::Result result = test.Db().ExecParams(
		"SELECT note FROM item_grants WHERE grant_id = $1",
		{storage::ParamInt64(grantId)}, false);

	REQUIRE(result.Ok());
	REQUIRE(result.Rows() == 1);
	return result.Text(0, 0);
}

} // namespace

TEST_CASE("donation is committed and survives a reconnect",
	"[db][repository][grants]")
{
	TestDatabase test;
	storage::AccountRepository repository = MakeRepository(test);

	STRUCT_ACCOUNTFILE file = MakeAccount("DONATOR");
	bool inserted = false;
	std::string error;
	REQUIRE(repository.SaveAccountFile(file, true, &inserted, &error));
	REQUIRE(inserted);

	const long long accountId = AccountId(test, "DONATOR");

	int newDonate = 0;
	REQUIRE(repository.AddDonate(accountId, 15, &newDonate, &error));
	REQUIRE(newDonate == 22);

	// A second connection sees the committed value (DBSrv restart).
	storage::StorageConfig config = test.Config();
	config.bcrypt_cost = 10;
	storage::Database reopened;
	REQUIRE(reopened.Connect(config, &error));
	storage::AccountRepository second(reopened, config);

	REQUIRE(second.AddDonate(accountId, 5, &newDonate, &error));
	REQUIRE(newDonate == 27);

	storage::Result stored = test.Db().ExecParams(
		"SELECT donate FROM accounts WHERE account_id = $1",
		{storage::ParamInt64(accountId)}, false);
	REQUIRE(stored.Ok());
	REQUIRE(stored.Int32(0, 0) == 27);

	// Negative adjustments are refused and leave the committed row intact.
	REQUIRE_FALSE(repository.AddDonate(accountId, -3, &newDonate, &error));
	REQUIRE_FALSE(error.empty());

	storage::Result unchanged = test.Db().ExecParams(
		"SELECT donate FROM accounts WHERE account_id = $1",
		{storage::ParamInt64(accountId)}, false);
	REQUIRE(unchanged.Ok());
	REQUIRE(unchanged.Int32(0, 0) == 27);

	// A missing account is reported as a failure.
	REQUIRE_FALSE(repository.AddDonate(999999, 1, &newDonate, &error));
	REQUIRE_FALSE(error.empty());

	// An overflowing update rolls the transaction back.
	test.Db().ExecParams(
		"UPDATE accounts SET donate = 2147483647 WHERE account_id = $1",
		{storage::ParamInt64(accountId)}, false);

	REQUIRE_FALSE(repository.AddDonate(accountId, 1, &newDonate, &error));
	REQUIRE_FALSE(error.empty());

	storage::Result rolledBack = test.Db().ExecParams(
		"SELECT donate FROM accounts WHERE account_id = $1",
		{storage::ParamInt64(accountId)}, false);
	REQUIRE(rolledBack.Ok());
	REQUIRE(rolledBack.Int32(0, 0) == 2147483647);
}

TEST_CASE("a pending item grant is delivered to cargo exactly once",
	"[db][repository][grants]")
{
	TestDatabase test;
	storage::AccountRepository repository = MakeRepository(test);

	STRUCT_ACCOUNTFILE file = MakeAccount("GRANTOFFLINE");
	bool inserted = false;
	std::string error;
	REQUIRE(repository.SaveAccountFile(file, true, &inserted, &error));

	const long long accountId = AccountId(test, "GRANTOFFLINE");
	long long grantId = 0;

	REQUIRE(repository.InsertItemGrant(accountId, 0, Item(500, 59, 513),
			"operator", &grantId, &error));
	REQUIRE(grantId > 0);

	std::vector<storage::ItemGrantRecord> pending;
	REQUIRE(repository.PendingItemGrants(&pending, 10, &error));
	REQUIRE(pending.size() == 1);
	REQUIRE(pending[0].grant_id == grantId);
	REQUIRE(std::string(pending[0].account_name.begin(),
		pending[0].account_name.end()) == "GRANTOFFLINE");
	REQUIRE(pending[0].item.index == 500);
	REQUIRE(pending[0].item.effect[0] == 59);
	REQUIRE(pending[0].item.effect[1] == 513);

	storage::ItemGrantOutcome outcome = storage::ItemGrantOutcome::Failed;
	REQUIRE(repository.DeliverItemGrantToCargo(grantId, &outcome, &error));
	REQUIRE(outcome == storage::ItemGrantOutcome::Applied);

	REQUIRE(HasCargoItem(test, accountId, 500));
	REQUIRE(GrantState(test, grantId) == 1);
	REQUIRE(GrantNote(test, grantId).find("account_cargo") != std::string::npos);

	REQUIRE(repository.PendingItemGrants(&pending, 10, &error));
	REQUIRE(pending.empty());

	// A retry sees a non-pending grant and does not duplicate the item.
	REQUIRE(repository.DeliverItemGrantToCargo(grantId, &outcome, &error));
	REQUIRE(outcome == storage::ItemGrantOutcome::AlreadyProcessed);

	storage::Result duplicates = test.Db().ExecParams(
		"SELECT count(*) FROM account_cargo "
		"WHERE account_id = $1 AND item_index = 500",
		{storage::ParamInt64(accountId)}, false);
	REQUIRE(duplicates.Ok());
	REQUIRE(duplicates.Int32(0, 0) == 1);
}

TEST_CASE("an online item grant is marked applied without cargo",
	"[db][repository][grants]")
{
	TestDatabase test;
	storage::AccountRepository repository = MakeRepository(test);

	STRUCT_ACCOUNTFILE file = MakeAccount("GRANTONLINE");
	bool inserted = false;
	std::string error;
	REQUIRE(repository.SaveAccountFile(file, true, &inserted, &error));

	const long long accountId = AccountId(test, "GRANTONLINE");
	long long grantId = 0;

	REQUIRE(repository.InsertItemGrant(accountId, 0, Item(501),
			"online", &grantId, &error));
	REQUIRE(repository.MarkItemGrantApplied(grantId, &error));

	REQUIRE(GrantState(test, grantId) == 1);
	REQUIRE_FALSE(HasCargoItem(test, accountId, 501));
	REQUIRE(CargoRows(test, accountId) == 0);

	// Marking an already applied grant is idempotent.
	REQUIRE(repository.MarkItemGrantApplied(grantId, &error));
	REQUIRE(GrantState(test, grantId) == 1);
}

TEST_CASE("item grant preserves packed 16-bit effects",
	"[db][repository][grants]")
{
	TestDatabase test;
	storage::AccountRepository repository = MakeRepository(test);

	STRUCT_ACCOUNTFILE file = MakeAccount("GRANTEFFECT");
	bool inserted = false;
	std::string error;
	REQUIRE(repository.SaveAccountFile(file, true, &inserted, &error));

	const long long accountId = AccountId(test, "GRANTEFFECT");
	const int high = static_cast<short>(0xFF3B);   // effect 59, value 255
	const int low = static_cast<short>(0xC000);    // effect 0, value 192

	long long grantId = 0;
	REQUIRE(repository.InsertItemGrant(accountId, 0, Item(3443, high, low),
			"capsule", &grantId, &error));

	std::vector<storage::ItemGrantRecord> pending;
	REQUIRE(repository.PendingItemGrants(&pending, 10, &error));
	REQUIRE(pending.size() == 1);
	REQUIRE(pending[0].item.effect[0] == high);
	REQUIRE(pending[0].item.effect[1] == low);

	storage::ItemGrantOutcome outcome = storage::ItemGrantOutcome::Failed;
	REQUIRE(repository.DeliverItemGrantToCargo(grantId, &outcome, &error));
	REQUIRE(outcome == storage::ItemGrantOutcome::Applied);

	storage::Result stored = test.Db().ExecParams(
		"SELECT effect0, effect1 FROM account_cargo "
		"WHERE account_id = $1 AND item_index = 3443",
		{storage::ParamInt64(accountId)}, true);

	REQUIRE(stored.Ok());
	REQUIRE(stored.Rows() == 1);
	REQUIRE(stored.Int16(0, 0) == high);
	REQUIRE(stored.Int16(0, 1) == low);
}

TEST_CASE("a full cargo marks the grant failed with a diagnostic",
	"[db][repository][grants]")
{
	TestDatabase test;
	storage::AccountRepository repository = MakeRepository(test);

	STRUCT_ACCOUNTFILE file = MakeAccount("GRANTFULL");
	bool inserted = false;
	std::string error;
	REQUIRE(repository.SaveAccountFile(file, true, &inserted, &error));

	const long long accountId = AccountId(test, "GRANTFULL");

	storage::Result filled = test.Db().ExecParams(
		"INSERT INTO account_cargo "
		"(account_id, position, item_index, effect0, effect1, effect2) "
		"SELECT $1, p, 401, 0, 0, 0 FROM generate_series(0, 127) AS p",
		{storage::ParamInt64(accountId)}, false);

	REQUIRE(filled.Ok());
	REQUIRE(CargoRows(test, accountId) == 128);

	long long grantId = 0;
	REQUIRE(repository.InsertItemGrant(accountId, 0, Item(600),
			"full", &grantId, &error));

	storage::ItemGrantOutcome outcome = storage::ItemGrantOutcome::Applied;
	REQUIRE(repository.DeliverItemGrantToCargo(grantId, &outcome, &error));

	REQUIRE(outcome == storage::ItemGrantOutcome::Failed);
	REQUIRE(GrantState(test, grantId) == 2);
	REQUIRE(GrantNote(test, grantId).find("no free account_cargo position")
		!= std::string::npos);
	REQUIRE_FALSE(HasCargoItem(test, accountId, 600));
}

TEST_CASE("item grant inserts validate their inputs",
	"[db][repository][grants]")
{
	TestDatabase test;
	storage::AccountRepository repository = MakeRepository(test);

	STRUCT_ACCOUNTFILE file = MakeAccount("GRANTINPUT");
	bool inserted = false;
	std::string error;
	REQUIRE(repository.SaveAccountFile(file, true, &inserted, &error));

	const long long accountId = AccountId(test, "GRANTINPUT");
	long long grantId = 0;

	REQUIRE_FALSE(repository.InsertItemGrant(0, 0, Item(500), "",
		&grantId, &error));
	REQUIRE_FALSE(error.empty());

	REQUIRE_FALSE(repository.InsertItemGrant(accountId, 0, Item(-1), "",
		&grantId, &error));
	REQUIRE_FALSE(error.empty());

	// A missing account violates the foreign key and is reported.
	REQUIRE_FALSE(repository.InsertItemGrant(999999, 0, Item(500), "",
		&grantId, &error));
	REQUIRE_FALSE(error.empty());

	storage::Result count = test.Db().Exec("SELECT count(*) FROM item_grants");
	REQUIRE(count.Ok());
	REQUIRE(count.Int32(0, 0) == 0);
}

TEST_CASE("a failed password transaction keeps the previous hash",
	"[db][repository][grants][security]")
{
	TestDatabase test;
	storage::AccountRepository repository = MakeRepository(test);

	STRUCT_ACCOUNTFILE file = MakeAccount("HASHKEEP");
	bool inserted = false;
	std::string error;
	REQUIRE(repository.SaveAccountFile(file, true, &inserted, &error));

	const long long accountId = AccountId(test, "HASHKEEP");

	storage::Result before = test.Db().ExecParams(
		"SELECT password_hash FROM accounts WHERE account_id = $1",
		{storage::ParamInt64(accountId)}, false);
	REQUIRE(before.Ok());
	const std::string hash = before.Text(0, 0);

	// An out-of-range bcrypt cost fails before the UPDATE is issued.
	storage::AccountRepository broken = MakeRepository(test, 99);
	REQUIRE_FALSE(broken.ChangePassword(accountId, "newpass", &error));
	REQUIRE_FALSE(error.empty());

	storage::Result after = test.Db().ExecParams(
		"SELECT password_hash FROM accounts WHERE account_id = $1",
		{storage::ParamInt64(accountId)}, false);
	REQUIRE(after.Ok());
	REQUIRE(after.Text(0, 0) == hash);

	// The valid repository still changes the credential.
	REQUIRE(repository.ChangePassword(accountId, "newpass", &error));

	bool matched = true;
	REQUIRE(repository.VerifyPassword(accountId, "newpass", &matched, &error));
	REQUIRE(matched);
}
