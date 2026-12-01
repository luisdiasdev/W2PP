/*
*   Copyright (C) {2015}  {VK, Charles TheHouse}
*
*   This program is free software: you can redistribute it and/or modify
*   it under the terms of the GNU General Public License as published by
*   the Free Software Foundation, either version 3 of the License, or
*   (at your option) any later version.
*
*   This program is distributed in the hope that it will be useful,
*   but WITHOUT ANY WARRANTY; without even the implied warranty of
*   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*   GNU General Public License for more details.
*
*   You should have received a copy of the GNU General Public License
*   along with this program.  If not, see [http://www.gnu.org/licenses/].
*
*   Contact at:
*/
#include <stdio.h>
#include <time.h>
#include <math.h>

#include "../Basedef.h"
#include "../net/Connection.h"
#include "../ItemEffect.h"

#include "CReadFiles.h"
#include "Server.h"
#include "Language.h"

const char* const CReadFiles::MOB_MERC_PATH = "../../Common/Settings/MobMerc.txt";
const char* const CReadFiles::ADMIN_PATH = "../../DBSRV/Run/Admin.txt";
const char* const CReadFiles::MAC_BLOCK_PATH = "../../DBSRV/Run/Mac.txt";
const char* const CReadFiles::CHALL_PATH = "../../Common/Chall_%2.2d_%2.2d.txt";
const char* const CReadFiles::GUILD_PATH = "../../Common/Guild_%2.2d_%2.2d.txt";
const char* const CReadFiles::GUILDCHAMP_PATH = "../../Common/ChampionCity_%2.2d_%2.2d.txt";


int CReadFiles::QuestCoin[5] = { 2000, 4000, 6000, 8000, 10000 };

int CReadFiles::QuestExp[5][2] =
{
	{ 1000, 500 },
	{ 2000, 1000 },
	{ 3000, 1500 },
	{ 4000, 2000 },
	{ 5000, 2500 }
};

int CReadFiles::QuestLevel[5][4] = 
{
	{39, 115, 39, 115},
	{115, 190, 115, 190},
	{190, 265, 190, 265},
	{265, 320, 265, 320},
	{320, 350, 320, 350}
};

CReadFiles::CReadFiles()
{
}

void CReadFiles::ReadMobMerc()
{
	FILE *fs = fopen(MOB_MERC_PATH, "rt");

	if (fs == NULL)
	{
		platform::ReportFatal("MobMerc.txt não foi encontrado.", MOB_MERC_PATH);

		return;
	}

	int Num = -1;

	char tp[1024];

	memset(tp, 0, 1023);

	while (1)
	{
		char *getret = fgets(tp, 1024, fs);

		if (getret == NULL)
			break;


		if (tp[0] == 47) //'\ '
			continue;

		else if (tp[0] == '#')
		{
			if (Num >= MAX_MOB_MERC)
				break;

			Num++;

			memset(&pMobMerc[Num], 0, sizeof(STRUCT_MERC));
		}

		else if (tp[0] != 13)
		{
			int pars = ParseMobMercString(Num, tp);

			if (pars == 0)
				continue;
		}
	}
	fclose(fs);
}

void CReadFiles::ReadAdmin()
{
	char ttt[256];

	FILE *fp = fopen(ADMIN_PATH, "r");

	if (fp == NULL)
		return;

	while (1)
	{
		int a, b, c, d;
		a = b = c = d = 0;

		char * ret = fgets((char*)ttt, 127, fp);

		if (ret == NULL)
			break;

		int idx = -1;

		for (int i = 0; i < 255; i++)
			if (ttt[i] == '.')
				ttt[i] = ' ';

		sscanf(ttt, "%d %d %d %d %d", &idx, &a, &b, &c, &d);

		unsigned int ip = (d << 24) + (c << 16) + (b << 8) + a;

		if (idx < 0 || idx >= MAX_ADMIN)
			continue;

		pAdminIP[idx] = ip;
	};

	fclose(fp);
}

void CReadFiles::ReadMacblock()
{
	char ttt[256];

	FILE *fp = fopen(MAC_BLOCK_PATH, "r");

	if (fp == NULL)
		return;

	while (1)
	{
		int a, b, c, d;
		a = b = c = d = 0;

		char * ret = fgets((char*)ttt, 127, fp);

		if (ret == NULL)
			break;

		int idx = -1;

		for (int i = 0; i < 255; i++)
			if (ttt[i] == '.')
				ttt[i] = ' ';

		sscanf(ttt, "%d %d %d %d %d", &idx, &a, &b, &c, &d);

		if (idx < 0 || idx >= MAX_MAC)
			continue;

		pMac[idx].Mac[0] = a;
		pMac[idx].Mac[1] = b;
		pMac[idx].Mac[2] = c;
		pMac[idx].Mac[3] = d;
	};

	fclose(fp);
}

void CReadFiles::ReadChallanger()
{
	char dir[256];

	sprintf(dir, CHALL_PATH, ServerGroup, ServerIndex);

	FILE *fp;

	fp = fopen(dir, "rt");

	if (fp == NULL)
		fp = fopen("Chall.txt", "rt");

	if (fp == NULL)
	{
		Log("err,reading chall.txt - can't open.txt", "-system", 0);

		return;
	}

	for (int i = 0; i < ValidGuild; i++)
		fscanf(fp, "%d", &pChallangerMoney[i]);

	fclose(fp);
}

void CReadFiles::WriteChallanger()
{
	char dir[256];

	sprintf(dir, CHALL_PATH, ServerGroup, ServerIndex);

	FILE *fp;

	fp = fopen(dir, "wt");

	if (fp == NULL)
		fp = fopen("Chall.txt", "wt");

	if (fp == NULL)
	{
		Log("err,writing chall.txt - can't open for write", "-system", 0);

		return;
	}

	for (int i = 0; i < ValidGuild; i++)
	{
		fprintf(fp, "%d ", pChallangerMoney[i]);
		fprintf(fp, "\n");
	}

	fclose(fp);
}

void CReadFiles::ReadGuild()
{
	GuildCounter = 0;

	char dir[256];

	sprintf(dir, GUILD_PATH, ServerGroup, ServerIndex);

	FILE *fp = NULL;

	fp = fopen(dir, "rb");

	if (fp == 0)
		fp = fopen("Guild.txt", "rb");

	if (fp == 0)
	{
		Log("err,Reading Guild error - can't open Guild.txt", "-system", 0);
		return;
	}

	for (int i = 0; i < 5; i++)
	{
		g_pGuildZone[i].ChargeGuild = 0;
		g_pGuildZone[i].ChallangeGuild = 0;
	}

	fscanf(fp, "%d", &GuildCounter);

	for (int i = 0; i < 5; i++)
		fscanf(fp, " %d", &g_pGuildZone[i].ChargeGuild);

	for (int i = 0; i < 5; i++)
		fscanf(fp, " %d", &g_pGuildZone[i].ChallangeGuild);

	for (int i = 0; i < 5; i++)
	{
		fscanf(fp, " %d", &g_pGuildZone[i].CityTax);

		if (g_pGuildZone[i].CityTax < 0 || g_pGuildZone[i].CityTax > 20)
			g_pGuildZone[i].CityTax = 10;
	}

	for (int i = 0; i < 5; i++)
		fscanf(fp, " %d", &g_pGuildZone[i].Clan);

	for (int i = 0; i < 5; i++)
		fscanf(fp, " %d", &g_pGuildZone[i].Victory);

	fclose(fp);

	if (GuildCounter == 0)
		Log("err, Reading Guild error - Guild counter zero", "-system", 0);
}

void CReadFiles::WriteGuild()
{
	char dir[256];

	sprintf(dir, GUILD_PATH, ServerGroup, ServerIndex);

	FILE *fp = NULL;

	fp = fopen(dir, "wt");

	if (fp == NULL)
		fp = fopen("Guild.txt", "wt");

	if (fp == NULL)
	{
		Log("err,Writting Guild error - can't open Guild.txt", "-system", 0);

		return;
	}

	fprintf(fp, "%d", GuildCounter);

	for (int i = 0; i < 5; i++)
		fprintf(fp, " %d", g_pGuildZone[i].ChargeGuild);

	fprintf(fp, "\n");

	for (int i = 0; i < 5; i++)
		fprintf(fp, " %d", g_pGuildZone[i].ChallangeGuild);

	fprintf(fp, "\n");

	for (int i = 0; i < 5; i++)
		fprintf(fp, " %d", g_pGuildZone[i].CityTax);

	fprintf(fp, "\n");

	for (int i = 0; i < 5; i++)
		fprintf(fp, " %d", g_pGuildZone[i].Clan);

	fprintf(fp, "\n");

	for (int i = 0; i < 5; i++)
		fprintf(fp, " %d", g_pGuildZone[i].Victory);

	fclose(fp);


	memset(dir, 0, sizeof(dir));
	sprintf(dir, GUILDCHAMP_PATH, ServerGroup, ServerIndex);

	fp = fopen(dir, "wt");

	if (fp == NULL)
	{
		Log("err,Writting Guild error - can't open GuildChamp.txt", "-system", 0);

		return;
	}

	char CityName[5][64] = { "Armia", "Arzan", "Erion", "Noatun", "Nipplehein" };

	for (int i = 0; i < 5; i++)
	{
		char GuildName[128];
		char Guildmark[128];

		BASE_GetGuildName(ServerGroup, g_pGuildZone[i].ChargeGuild, GuildName);
		
		sprintf(Guildmark, "b01%06d.bmp", g_pGuildZone[i].ChargeGuild);

		fprintf(fp, "%s %s %s", CityName[i], GuildName, Guildmark);

		fprintf(fp, "\n");
	}

	fclose(fp);
}
