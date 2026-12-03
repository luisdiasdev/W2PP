#include "GuildRepository.h"

#include <algorithm>
#include <string>
#include <vector>

namespace storage
{
namespace
{

std::string TableError(const char *table, const std::string &message)
{
	return std::string("guild state table ") + table + ": " + message;
}

GuildStateRecord ReadState(const Result &result, int row)
{
	GuildStateRecord state;
	state.group_id = result.Int32(row, 0);
	state.server_id = result.Int32(row, 1);
	state.guild_counter = result.Int32(row, 2);
	state.revision = result.Int64(row, 3);
	return state;
}

GuildZoneRecord ReadZone(const Result &result, int row)
{
	GuildZoneRecord zone;
	zone.group_id = result.Int32(row, 0);
	zone.server_id = result.Int32(row, 1);
	zone.zone_id = result.Int16(row, 2);
	zone.charge_guild = result.Int32(row, 3);
	zone.challenge_guild = result.Int32(row, 4);
	zone.city_tax = result.Int16(row, 5);
	zone.clan = result.Int16(row, 6);
	zone.victory = result.Int16(row, 7);
	zone.challenge_money = result.Int32(row, 8);
	return zone;
}

GuildInfoRecord ReadInfo(const Result &result, int row)
{
	GuildInfoRecord info;
	info.group_id = result.Int32(row, 0);
	info.guild_id = result.Int32(row, 1);
	info.fame = result.Int16(row, 2);
	info.clan = result.Int16(row, 3);
	info.citizen = result.Int16(row, 4);
	return info;
}

GuildRelationRecord ReadRelation(const Result &result, int row)
{
	GuildRelationRecord relation;
	relation.group_id = result.Int32(row, 0);
	relation.guild_id = result.Int32(row, 1);
	relation.kind = result.Int16(row, 2);
	relation.target_guild = result.Int32(row, 3);
	return relation;
}

GuildNameRecord ReadName(const Result &result, int row)
{
	GuildNameRecord name;
	name.group_id = result.Int32(row, 0);
	name.server_id = result.Int32(row, 1);
	name.guild_id = result.Int32(row, 2);
	name.name = result.Bytes(row, 3);
	return name;
}

GuildTransferRecord ReadTransfer(const Result &result, int row)
{
	GuildTransferRecord transfer;
	transfer.group_id = result.Int32(row, 0);
	transfer.sequence = result.Int32(row, 1);
	transfer.source_conn = result.Int32(row, 2);
	transfer.source_guild = result.Int32(row, 3);
	return transfer;
}

bool LoadZones(Database &database, int group, int server,
	GuildZoneRecord zones[5], bool *found, std::string *error)
{
	Result result = database.ExecParams(
		"SELECT group_id, server_id, zone_id, charge_guild, challenge_guild, "
		"city_tax, clan, victory, challenge_money "
		"FROM guild_zone WHERE group_id=$1 AND server_id=$2 ORDER BY zone_id",
		{ParamInt(group), ParamInt(server)}, true);

	if (!result.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_zone", result.Error());
		return false;
	}

	*found = result.Rows() > 0;

	for (int row = 0; row < result.Rows(); ++row)
	{
		GuildZoneRecord zone = ReadZone(result, row);

		if (zone.zone_id >= 0 && zone.zone_id < 5)
			zones[zone.zone_id] = zone;
	}

	return true;
}

bool InsertDefaultZones(Database &database, int group, int server,
	std::string *error)
{
	for (int zone = 0; zone < 5; ++zone)
	{
		Result insert = database.ExecParams(
			"INSERT INTO guild_zone (group_id, server_id, zone_id, city_tax) "
			"VALUES ($1, $2, $3, 10) "
			"ON CONFLICT (group_id, server_id, zone_id) DO NOTHING",
			{ParamInt(group), ParamInt(server), ParamInt(zone)}, false);

		if (!insert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_zone", insert.Error());
			return false;
		}
	}

	return true;
}

} // namespace

GuildRepository::GuildRepository(Database &database)
	: database_(database)
{
}

bool GuildRepository::LoadGroup(int group, GuildGroupState *out,
	std::string *error)
{
	if (out == nullptr)
		return false;

	*out = GuildGroupState();

	Transaction transaction(database_);
	std::string transactionError;

	if (!transaction.Begin(&transactionError, "REPEATABLE READ"))
	{
		if (error != nullptr)
			*error = "load guild state: " + transactionError;
		return false;
	}

	Result states = database_.ExecParams(
		"SELECT group_id, server_id, guild_counter, revision "
		"FROM guild_state WHERE group_id=$1 ORDER BY server_id",
		{ParamInt(group)}, true);

	if (!states.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_state", states.Error());
		return false;
	}

	for (int row = 0; row < states.Rows(); ++row)
		out->states.push_back(ReadState(states, row));

	Result zones = database_.ExecParams(
		"SELECT group_id, server_id, zone_id, charge_guild, challenge_guild, "
		"city_tax, clan, victory, challenge_money "
		"FROM guild_zone WHERE group_id=$1 ORDER BY server_id, zone_id",
		{ParamInt(group)}, true);

	if (!zones.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_zone", zones.Error());
		return false;
	}

	for (int row = 0; row < zones.Rows(); ++row)
		out->zones.push_back(ReadZone(zones, row));

	Result info = database_.ExecParams(
		"SELECT group_id, guild_id, fame, clan, citizen "
		"FROM guild_info WHERE group_id=$1 ORDER BY guild_id",
		{ParamInt(group)}, true);

	if (!info.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_info", info.Error());
		return false;
	}

	for (int row = 0; row < info.Rows(); ++row)
		out->info.push_back(ReadInfo(info, row));

	Result relations = database_.ExecParams(
		"SELECT group_id, guild_id, kind, target_guild "
		"FROM guild_relation WHERE group_id=$1 ORDER BY guild_id, kind",
		{ParamInt(group)}, true);

	if (!relations.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_relation", relations.Error());
		return false;
	}

	for (int row = 0; row < relations.Rows(); ++row)
		out->relations.push_back(ReadRelation(relations, row));

	Result names = database_.ExecParams(
		"SELECT group_id, server_id, guild_id, name "
		"FROM guild_name WHERE group_id=$1 ORDER BY server_id, guild_id",
		{ParamInt(group)}, true);

	if (!names.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_name", names.Error());
		return false;
	}

	for (int row = 0; row < names.Rows(); ++row)
		out->names.push_back(ReadName(names, row));

	Result transfers = database_.ExecParams(
		"SELECT group_id, sequence, source_conn, source_guild "
		"FROM guild_transfer WHERE group_id=$1 ORDER BY sequence",
		{ParamInt(group)}, true);

	if (!transfers.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_transfer", transfers.Error());
		return false;
	}

	for (int row = 0; row < transfers.Rows(); ++row)
		out->transfers.push_back(ReadTransfer(transfers, row));

	if (!transaction.Commit(&transactionError))
	{
		if (error != nullptr)
			*error = "load guild state: " + transactionError;
		return false;
	}

	return true;
}

bool GuildRepository::EnsureServer(int group, int server,
	GuildStateRecord *state, GuildZoneRecord zones[5], std::string *error)
{
	if (state == nullptr || zones == nullptr)
		return false;

	Transaction transaction(database_);
	std::string transactionError;

	if (!transaction.Begin(&transactionError, "SERIALIZABLE"))
	{
		if (error != nullptr)
			*error = "ensure guild state: " + transactionError;
		return false;
	}

	Result existing = database_.ExecParams(
		"SELECT group_id, server_id, guild_counter, revision "
		"FROM guild_state WHERE group_id=$1 AND server_id=$2 FOR UPDATE",
		{ParamInt(group), ParamInt(server)}, true);

	if (!existing.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_state", existing.Error());
		return false;
	}

	if (existing.Rows() == 0)
	{
		Result insert = database_.ExecParams(
			"INSERT INTO guild_state (group_id, server_id, guild_counter, revision) "
			"VALUES ($1, $2, 1, 0)",
			{ParamInt(group), ParamInt(server)}, false);

		if (!insert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_state", insert.Error());
			return false;
		}

		if (!InsertDefaultZones(database_, group, server, error))
			return false;
	}
	else
	{
		*state = ReadState(existing, 0);

		if (!InsertDefaultZones(database_, group, server, error))
			return false;
	}

	bool zonesFound = false;

	if (!LoadZones(database_, group, server, zones, &zonesFound, error))
		return false;

	Result stored = database_.ExecParams(
		"SELECT group_id, server_id, guild_counter, revision "
		"FROM guild_state WHERE group_id=$1 AND server_id=$2",
		{ParamInt(group), ParamInt(server)}, true);

	if (!stored.Ok() || stored.Rows() == 0)
	{
		if (error != nullptr)
			*error = TableError("guild_state", stored.Ok()
				? "row disappeared" : stored.Error());
		return false;
	}

	*state = ReadState(stored, 0);

	if (!transaction.Commit(&transactionError))
	{
		if (error != nullptr)
			*error = "ensure guild state: " + transactionError;
		return false;
	}

	(void)zonesFound;
	return true;
}

GuildStateSaveResult GuildRepository::SaveState(const GuildStateRecord &state,
	const GuildZoneRecord zones[5], long long *stored_revision,
	std::string *error)
{
	if (zones == nullptr)
	{
		if (error != nullptr)
			*error = "save guild state: missing zones";
		return GuildStateSaveResult::Error;
	}

	if (stored_revision != nullptr)
		*stored_revision = 0;

	Transaction transaction(database_);
	std::string transactionError;

	if (!transaction.Begin(&transactionError, "SERIALIZABLE"))
	{
		if (error != nullptr)
			*error = "save guild state: " + transactionError;
		return GuildStateSaveResult::Error;
	}

	Result existing = database_.ExecParams(
		"SELECT revision FROM guild_state "
		"WHERE group_id=$1 AND server_id=$2 FOR UPDATE",
		{ParamInt(state.group_id), ParamInt(state.server_id)}, true);

	if (!existing.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_state", existing.Error());
		return GuildStateSaveResult::Error;
	}

	long long current = existing.Rows() > 0 ? existing.Int64(0, 0) : -1;

	if (existing.Rows() > 0 && state.revision <= current)
	{
		if (stored_revision != nullptr)
			*stored_revision = current;

		transaction.Commit(&transactionError);
		return GuildStateSaveResult::Stale;
	}

	if (existing.Rows() == 0)
	{
		Result insert = database_.ExecParams(
			"INSERT INTO guild_state "
			"(group_id, server_id, guild_counter, revision, updated_at) "
			"VALUES ($1, $2, $3, $4, now())",
			{
				ParamInt(state.group_id),
				ParamInt(state.server_id),
				ParamInt(state.guild_counter),
				ParamInt64(state.revision),
			}, false);

		if (!insert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_state", insert.Error());
			return GuildStateSaveResult::Error;
		}
	}
	else
	{
		Result update = database_.ExecParams(
			"UPDATE guild_state SET guild_counter=$1, revision=$2, updated_at=now() "
			"WHERE group_id=$3 AND server_id=$4",
			{
				ParamInt(state.guild_counter),
				ParamInt64(state.revision),
				ParamInt(state.group_id),
				ParamInt(state.server_id),
			}, false);

		if (!update.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_state", update.Error());
			return GuildStateSaveResult::Error;
		}
	}

	for (int zone = 0; zone < 5; ++zone)
	{
		GuildZoneRecord row = zones[zone];
		row.group_id = state.group_id;
		row.server_id = state.server_id;
		row.zone_id = zone;

		Result upsert = database_.ExecParams(
			"INSERT INTO guild_zone (group_id, server_id, zone_id, charge_guild, "
			"challenge_guild, city_tax, clan, victory, challenge_money) "
			"VALUES ($1,$2,$3,$4,$5,$6,$7,$8,$9) "
			"ON CONFLICT (group_id, server_id, zone_id) DO UPDATE SET "
			"charge_guild=EXCLUDED.charge_guild, "
			"challenge_guild=EXCLUDED.challenge_guild, "
			"city_tax=EXCLUDED.city_tax, clan=EXCLUDED.clan, "
			"victory=EXCLUDED.victory, challenge_money=EXCLUDED.challenge_money",
			{
				ParamInt(row.group_id),
				ParamInt(row.server_id),
				ParamInt(row.zone_id),
				ParamInt(row.charge_guild),
				ParamInt(row.challenge_guild),
				ParamInt(row.city_tax),
				ParamInt(row.clan),
				ParamInt(row.victory),
				ParamInt(row.challenge_money),
			}, false);

		if (!upsert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_zone", upsert.Error());
			return GuildStateSaveResult::Error;
		}
	}

	if (!transaction.Commit(&transactionError))
	{
		if (error != nullptr)
			*error = "save guild state: " + transactionError;
		return GuildStateSaveResult::Error;
	}

	if (stored_revision != nullptr)
		*stored_revision = state.revision;

	return GuildStateSaveResult::Saved;
}

bool GuildRepository::SaveInfo(const GuildInfoRecord &record,
	std::string *error)
{
	Result result = database_.ExecParams(
		"INSERT INTO guild_info (group_id, guild_id, fame, clan, citizen) "
		"VALUES ($1,$2,$3,$4,$5) ON CONFLICT (group_id, guild_id) DO UPDATE SET "
		"fame=EXCLUDED.fame, clan=EXCLUDED.clan, citizen=EXCLUDED.citizen",
		{
			ParamInt(record.group_id),
			ParamInt(record.guild_id),
			ParamInt(record.fame),
			ParamInt(record.clan),
			ParamInt(record.citizen),
		}, false);

	if (!result.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_info", result.Error());
		return false;
	}

	return true;
}

bool GuildRepository::SaveRelation(const GuildRelationRecord &record,
	std::string *error)
{
	Result result = database_.ExecParams(
		"INSERT INTO guild_relation (group_id, guild_id, kind, target_guild) "
		"VALUES ($1,$2,$3,$4) "
		"ON CONFLICT (group_id, guild_id, kind) DO UPDATE SET "
		"target_guild=EXCLUDED.target_guild",
		{
			ParamInt(record.group_id),
			ParamInt(record.guild_id),
			ParamInt(record.kind),
			ParamInt(record.target_guild),
		}, false);

	if (!result.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_relation", result.Error());
		return false;
	}

	return true;
}

bool GuildRepository::SaveName(const GuildNameRecord &record,
	std::string *error)
{
	Result result = database_.ExecParams(
		"INSERT INTO guild_name (group_id, server_id, guild_id, name) "
		"VALUES ($1,$2,$3,$4) ON CONFLICT (group_id, server_id, guild_id) "
		"DO UPDATE SET name=EXCLUDED.name",
		{
			ParamInt(record.group_id),
			ParamInt(record.server_id),
			ParamInt(record.guild_id),
			ParamBytes(record.name),
		}, false);

	if (!result.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_name", result.Error());
		return false;
	}

	return true;
}

bool GuildRepository::SaveTransfer(const GuildTransferRecord &record,
	std::string *error)
{
	Result result = database_.ExecParams(
		"INSERT INTO guild_transfer (group_id, sequence, source_conn, source_guild) "
		"VALUES ($1,$2,$3,$4) "
		"ON CONFLICT (group_id, sequence) DO UPDATE SET "
		"source_conn=EXCLUDED.source_conn, source_guild=EXCLUDED.source_guild",
		{
			ParamInt(record.group_id),
			ParamInt(record.sequence),
			ParamInt(record.source_conn),
			ParamInt(record.source_guild),
		}, false);

	if (!result.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_transfer", result.Error());
		return false;
	}

	return true;
}

bool GuildRepository::LoadTransfers(int group,
	std::vector<GuildTransferRecord> *out, std::string *error)
{
	if (out == nullptr)
		return false;

	out->clear();

	Result result = database_.ExecParams(
		"SELECT group_id, sequence, source_conn, source_guild "
		"FROM guild_transfer WHERE group_id=$1 ORDER BY sequence",
		{ParamInt(group)}, true);

	if (!result.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_transfer", result.Error());
		return false;
	}

	for (int row = 0; row < result.Rows(); ++row)
		out->push_back(ReadTransfer(result, row));

	return true;
}

bool GuildRepository::AnyRows(int group, bool *any, std::string *error)
{
	if (any == nullptr)
		return false;

	Result result = database_.ExecParams(
		"SELECT EXISTS (SELECT 1 FROM guild_state WHERE group_id=$1) "
		"OR EXISTS (SELECT 1 FROM guild_zone WHERE group_id=$1) "
		"OR EXISTS (SELECT 1 FROM guild_info WHERE group_id=$1) "
		"OR EXISTS (SELECT 1 FROM guild_relation WHERE group_id=$1) "
		"OR EXISTS (SELECT 1 FROM guild_name WHERE group_id=$1) "
		"OR EXISTS (SELECT 1 FROM guild_transfer WHERE group_id=$1)",
		{ParamInt(group)}, true);

	if (!result.Ok())
	{
		if (error != nullptr)
			*error = TableError("guild_state", result.Error());
		return false;
	}

	*any = result.Bool(0, 0);
	return true;
}

bool GuildRepository::ReplaceGroup(int group, const GuildGroupState &rows,
	std::string *error)
{
	Transaction transaction(database_);

	std::string transactionError;

	if (!transaction.Begin(&transactionError, "SERIALIZABLE"))
	{
		if (error != nullptr)
			*error = "import guild state: " + transactionError;
		return false;
	}

	const char *tables[] = {
		"guild_zone", "guild_state", "guild_info",
		"guild_relation", "guild_name", "guild_transfer",
	};

	for (const char *table : tables)
	{
		Result removed = database_.ExecParams(
			std::string("DELETE FROM ") + table + " WHERE group_id=$1",
			{ParamInt(group)}, false);

		if (!removed.Ok())
		{
			if (error != nullptr)
				*error = TableError(table, removed.Error());
			return false;
		}
	}

	for (const GuildStateRecord &state : rows.states)
	{
		Result insert = database_.ExecParams(
			"INSERT INTO guild_state "
			"(group_id, server_id, guild_counter, revision) VALUES ($1,$2,$3,$4)",
			{
				ParamInt(group),
				ParamInt(state.server_id),
				ParamInt(state.guild_counter),
				ParamInt64(state.revision),
			}, false);

		if (!insert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_state", insert.Error());
			return false;
		}
	}

	for (const GuildZoneRecord &zone : rows.zones)
	{
		Result insert = database_.ExecParams(
			"INSERT INTO guild_zone (group_id, server_id, zone_id, charge_guild, "
			"challenge_guild, city_tax, clan, victory, challenge_money) "
			"VALUES ($1,$2,$3,$4,$5,$6,$7,$8,$9)",
			{
				ParamInt(group),
				ParamInt(zone.server_id),
				ParamInt(zone.zone_id),
				ParamInt(zone.charge_guild),
				ParamInt(zone.challenge_guild),
				ParamInt(zone.city_tax),
				ParamInt(zone.clan),
				ParamInt(zone.victory),
				ParamInt(zone.challenge_money),
			}, false);

		if (!insert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_zone", insert.Error());
			return false;
		}
	}

	for (const GuildInfoRecord &info : rows.info)
	{
		Result insert = database_.ExecParams(
			"INSERT INTO guild_info (group_id, guild_id, fame, clan, citizen) "
			"VALUES ($1,$2,$3,$4,$5)",
			{
				ParamInt(group),
				ParamInt(info.guild_id),
				ParamInt(info.fame),
				ParamInt(info.clan),
				ParamInt(info.citizen),
			}, false);

		if (!insert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_info", insert.Error());
			return false;
		}
	}

	for (const GuildRelationRecord &relation : rows.relations)
	{
		Result insert = database_.ExecParams(
			"INSERT INTO guild_relation (group_id, guild_id, kind, target_guild) "
			"VALUES ($1,$2,$3,$4)",
			{
				ParamInt(group),
				ParamInt(relation.guild_id),
				ParamInt(relation.kind),
				ParamInt(relation.target_guild),
			}, false);

		if (!insert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_relation", insert.Error());
			return false;
		}
	}

	for (const GuildNameRecord &name : rows.names)
	{
		Result insert = database_.ExecParams(
			"INSERT INTO guild_name (group_id, server_id, guild_id, name) "
			"VALUES ($1,$2,$3,$4)",
			{
				ParamInt(group),
				ParamInt(name.server_id),
				ParamInt(name.guild_id),
				ParamBytes(name.name),
			}, false);

		if (!insert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_name", insert.Error());
			return false;
		}
	}

	for (const GuildTransferRecord &transfer : rows.transfers)
	{
		Result insert = database_.ExecParams(
			"INSERT INTO guild_transfer "
			"(group_id, sequence, source_conn, source_guild) VALUES ($1,$2,$3,$4)",
			{
				ParamInt(group),
				ParamInt(transfer.sequence),
				ParamInt(transfer.source_conn),
				ParamInt(transfer.source_guild),
			}, false);

		if (!insert.Ok())
		{
			if (error != nullptr)
				*error = TableError("guild_transfer", insert.Error());
			return false;
		}
	}

	if (!transaction.Commit(&transactionError))
	{
		if (error != nullptr)
			*error = "import guild state: " + transactionError;
		return false;
	}

	return true;
}

} // namespace storage
