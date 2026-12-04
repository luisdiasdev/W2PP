#include "ClientArtifacts.h"

#include "Basedef.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace content
{
namespace
{

constexpr int kMessageWidth = 128;

bool WriteFile(const std::string &path, const std::string &bytes,
	std::string *error)
{
	std::error_code code;
	std::filesystem::create_directories(
		std::filesystem::path(path).parent_path(), code);

	std::ofstream stream(path, std::ios::binary | std::ios::trunc);

	if (!stream)
	{
		if (error != nullptr)
			*error = "cannot write " + path;

		return false;
	}

	stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));

	if (!stream)
	{
		if (error != nullptr)
			*error = "cannot write " + path;

		return false;
	}

	return true;
}

std::string Obfuscated(const void *data, std::size_t size, unsigned char key)
{
	std::string buffer(static_cast<const char *>(data), size);

	for (char &character : buffer)
		character = static_cast<char>(character ^ key);

	return buffer;
}

std::string WithSalt(std::string bytes, std::int32_t salt)
{
	char raw[sizeof(std::int32_t)];
	std::memcpy(raw, &salt, sizeof(raw));
	bytes.append(raw, sizeof(raw));
	return bytes;
}

} // namespace

bool WriteItemArtifact(const STRUCT_ITEMLIST *items, const std::string &dataPath,
	const std::string &headerPath, std::int32_t salt, std::string *error)
{
	if (items == nullptr)
		return false;

	const int size = sizeof(STRUCT_ITEMLIST) * MAX_ITEMLIST;
	std::string buffer = Obfuscated(items, static_cast<std::size_t>(size),
		0x5A);
	const int sum = BASE_GetSum2(buffer.data(), size);

	if (!WriteFile(dataPath, WithSalt(buffer, salt), error))
		return false;

	return WriteFile(headerPath, "#define ITEM_CHECKSUM " + std::to_string(sum)
		+ "\n", error);
}

bool WriteSkillArtifact(const STRUCT_SPELL *skills, const std::string &dataPath,
	const std::string &headerPath, std::int32_t salt, std::string *error)
{
	if (skills == nullptr)
		return false;

	const int size = sizeof(STRUCT_SPELL) * MAX_SKILLINDEX;
	std::string buffer = Obfuscated(skills, static_cast<std::size_t>(size),
		0x5A);
	const int sum = BASE_GetSum2(buffer.data(), size);

	if (!WriteFile(dataPath, WithSalt(buffer, salt), error))
		return false;

	return WriteFile(headerPath, "#define SKILL_CHECKSUM "
		+ std::to_string(sum), error);
}

bool WriteMessageArtifact(const char *messages, const std::string &dataPath,
	std::string *error)
{
	if (messages == nullptr)
		return false;

	const int size = MAX_STRING * kMessageWidth;
	std::string buffer = Obfuscated(messages, static_cast<std::size_t>(size),
		0x5A);
	const int sum = BASE_GetSum(buffer.data(), size);

	char trailer[sizeof(sum)];
	std::memcpy(trailer, &sum, sizeof(trailer));
	buffer.append(trailer, sizeof(trailer));

	return WriteFile(dataPath, buffer, error);
}

bool WriteInitItemArtifact(const STRUCT_INITITEM *initItems,
	const std::string &dataPath, std::string *error)
{
	if (initItems == nullptr)
		return false;

	const int size = sizeof(STRUCT_INITITEM) * MAX_INITITEM;
	return WriteFile(dataPath, Obfuscated(initItems,
		static_cast<std::size_t>(size), 0xFF), error);
}

bool WriteClientArtifacts(const Snapshot &snapshot, const ClientSalts &salts,
	const std::string &outputDir, std::string *error)
{
	if (error != nullptr)
		error->clear();

	std::vector<STRUCT_ITEMLIST> items(MAX_ITEMLIST);
	std::vector<STRUCT_SPELL> skills(MAX_SKILLINDEX);
	std::vector<char> messages(
		static_cast<std::size_t>(MAX_STRING) * kMessageWidth, 0);
	std::vector<STRUCT_INITITEM> initItems(MAX_INITITEM);

	for (const ItemEntry &item : snapshot.items)
	{
		if (item.index < 0 || item.index >= MAX_ITEMLIST)
			continue;

		STRUCT_ITEMLIST &target = items[item.index];

		std::strncpy(target.Name, item.name.c_str(), sizeof(target.Name) - 1);
		target.IndexMesh = static_cast<short>(item.mesh);
		target.IndexTexture = static_cast<short>(item.texture);
		target.IndexVisualEffect = static_cast<short>(item.visual_effect);
		target.ReqLvl = static_cast<short>(item.req[0]);
		target.ReqStr = static_cast<short>(item.req[1]);
		target.ReqInt = static_cast<short>(item.req[2]);
		target.ReqDex = static_cast<short>(item.req[3]);
		target.ReqCon = static_cast<short>(item.req[4]);
		target.Price = item.price;
		target.nUnique = static_cast<short>(item.unique);
		target.nPos = static_cast<short>(item.pos);
		target.Extra = static_cast<short>(item.extra);
		target.Grade = static_cast<short>(item.grade);

		for (int i = 0; i < MAX_STATICEFFECT; ++i)
		{
			target.stEffect[i].sEffect
				= static_cast<short>(item.effects[i].effect);
			target.stEffect[i].sValue
				= static_cast<short>(item.effects[i].value);
		}
	}

	for (const SkillEntry &skill : snapshot.skills)
	{
		if (skill.index < 0 || skill.index >= MAX_SKILLINDEX)
			continue;

		STRUCT_SPELL &target = skills[skill.index];
		target.SkillPoint = skill.skill_point;
		target.TargetType = skill.target_type;
		target.ManaSpent = skill.mana;
		target.Delay = skill.delay;
		target.Range = skill.range;
		target.InstanceType = skill.instance_type;
		target.InstanceValue = skill.instance_value;
		target.TickType = skill.tick_type;
		target.TickValue = skill.tick_value;
		target.AffectType = skill.affect_type;
		target.AffectValue = skill.affect_value;
		target.AffectTime = skill.affect_time;
		target.InstanceAttribute = skill.instance_attribute;
		target.TickAttribute = skill.tick_attribute;
		target.Aggressive = skill.aggressive;
		target.MaxTarget = skill.max_target;
		target.bParty = skill.party;
		target.AffectResist = skill.affect_resist;
		target.Passive = skill.passive;

		for (int i = 0; i < kSkillActions; ++i)
			target.Act[i] = static_cast<unsigned char>(skill.action[i]);
	}

	for (const MessageEntry &message : snapshot.messages)
	{
		if (message.id < 0 || message.id >= MAX_STRING)
			continue;

		char *row = messages.data()
			+ static_cast<std::size_t>(message.id) * kMessageWidth;
		std::strncpy(row, message.text.c_str(), kMessageWidth - 1);
		row[kMessageWidth - 1] = 0;
	}

	std::size_t initItemCount = 0;

	for (const InitItemEntry &item : snapshot.init_items)
	{
		if (initItemCount >= static_cast<std::size_t>(MAX_INITITEM))
			break;

		STRUCT_INITITEM &target = initItems[initItemCount];
		target.PosX = static_cast<short>(item.x);
		target.PosY = static_cast<short>(item.y);
		target.ItemIndex = static_cast<short>(item.index);
		target.Rotate = static_cast<short>(item.rotate);
		++initItemCount;
	}

	const std::filesystem::path root(outputDir);

	if (!WriteItemArtifact(items.data(), (root / "ItemList.bin").string(),
			(root / "ItemCSum.h").string(), salts.item, error))
		return false;

	if (!WriteSkillArtifact(skills.data(), (root / "SkillData.bin").string(),
			(root / "SkillCSum.h").string(), salts.skill, error))
		return false;

	if (!WriteMessageArtifact(messages.data(),
			(root / "UI" / "strdef.bin").string(), error))
		return false;

	return WriteInitItemArtifact(initItems.data(),
		(root / "InitItem.bin").string(), error);
}

} // namespace content
