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
#include <string.h>
#include <string>
#include <vector>
#include <list>
#include <map>

#include "CNPCGene.h"
#include "Server.h"

using namespace std;

CNPCGenerator::CNPCGenerator()
{
	NumList = 0;
	NumRegion = 0;

	memset(pList, 0, sizeof(NPCGENLIST)* MAX_NPCGENERATOR);
	memset(pRegion, 0, sizeof(MAPREGION)* MAX_NPCGENERATOR);
}

CNPCGenerator::~CNPCGenerator()
{
}


void CNPCGenerator::ReadRegion()
{
	FILE *fp = NULL;

	fp = fopen("Regions.txt", "rb");

	if (fp == NULL)
	{
		platform::ReportWarning("Não foi possivel carregar regions.txt", "WARNING!");
		return;
	}

	while (1)
	{
		char *ret = fgets(temp, 1023, fp);

		if (ret == NULL)
			break;

		sscanf(temp, "%d, %d, %d, %d = %s", &pRegion[NumRegion].minX, &pRegion[NumRegion].minY, &pRegion[NumRegion].maxX, &pRegion[NumRegion].maxY, pRegion[NumRegion].RegionName);

		NumRegion++;
	}
	fclose(fp);
}

void CNPCGenerator::DropList()
{
	list<char*> MobList;

	for (int i = 0; i < NumList; i++)
	{
		int Leader = 1;
		int Follower = 1;

		for (list<char*>::iterator l = MobList.begin(); l != MobList.end(); ++l)
		{
			if (strncmp(*l, pList[i].Leader.MobName, strlen(pList[i].Leader.MobName)) == 0)
				Leader = 0;

			if (strncmp(*l, pList[i].Follower.MobName, strlen(pList[i].Leader.MobName)) == 0)
				Follower = 0;
		}

		if (Leader == 0 && Follower == 0)
			continue;

		char filename[256];

		int j = 0;

		for (j = 0; j < NumRegion; j++)
		{
			if (pList[i].SegmentListX[0] >= pRegion[j].minX && pList[i].SegmentListY[0] >= pRegion[j].minY &&
				pList[i].SegmentListX[0] <= pRegion[j].maxX && pList[i].SegmentListY[0] <= pRegion[j].maxY)
			{
				strcpy(filename, pRegion[j].RegionName);
				break;
			}
		}

		if (j == NumRegion)
			strcpy(filename, "Zona_Desconhecida");

		sprintf(temp, "./Drop/%s.txt", filename);
		FILE *fp = fopen(temp, "a+");

		if (Leader)
		{
			STRUCT_MOB *MOB = &pList[i].Leader;

			fprintf(fp, "MobName: %s\r\n\n", MOB->MobName);

			int count = 0;

			for (int k = 0; k < MAX_CARRY; k++)
			{
				if (MOB->Carry[k].sIndex == 0 || MOB->Carry[k].sIndex == 419 || MOB->Carry[k].sIndex == 420 || MOB->Carry[k].sIndex == 412 || MOB->Carry[k].sIndex == 413)
					continue;

				int price = g_pItemList[MOB->Carry[k].sIndex].Price;
				
				//if (price < 100000)
				//	continue;

				int chance = 0;

				if (k >= 0 && k <= 7)
					chance = 1000;

				else if (k >= 8 && k <= 11)
					chance = 4;

				else if (k >= 12 && k <= 23)
					chance = 1000;

				else if (k >= 24 && k <= 55)
					chance = 1000;

				else if (k == 56)
					chance = 1;

				else if (k == 57)
					chance = 100;

				else if (k == 58)
					chance = 500;

				else if (k >= 60)
					chance = 2500;

				else if (k == 61 || k == 62)
					chance = 5000;

				else
					chance = 10000;

				fprintf(fp, "%s(%d)(1/%d), ", g_pItemList[MOB->Carry[k].sIndex].Name, MOB->Carry[k].sIndex, chance);

				if (++count % 5 == 0)
					fputs("\r\n", fp);
			}
			fputs("\r\n", fp);
			for (int k = 0; k < MAX_CARRY; k++)
			{
				if (MOB->Carry[k].sIndex == 0 || MOB->Carry[k].sIndex != 419 && MOB->Carry[k].sIndex != 420 && MOB->Carry[k].sIndex != 412 && MOB->Carry[k].sIndex != 413)
					continue;

				int price = g_pItemList[MOB->Carry[k].sIndex].Price;

				//if (price < 100000)
				//	continue;

				int chance = 0;

				if (k >= 0 && k <= 7)
					chance = 1000;

				else if (k >= 8 && k <= 11)
					chance = 4;

				else if (k >= 12 && k <= 23)
					chance = 1000;

				else if (k >= 24 && k <= 55)
					chance = 1000;

				else if (k == 56)
					chance = 1;

				else if (k == 57)
					chance = 100;

				else if (k == 58)
					chance = 500;

				else if (k >= 60)
					chance = 2500;

				else if (k == 61 || k == 62)
					chance = 5000;

				else
					chance = 10000;

				fprintf(fp, "%s(%d)(1/%d), ", g_pItemList[MOB->Carry[k].sIndex].Name, MOB->Carry[k].sIndex, chance);

				if (++count % 5 == 0)
					fputs("\r\n", fp);
			}

			if (count % 5)
				fputs("\r\n", fp);

			fputs("\r\n", fp);

			MobList.push_back(MOB->MobName);
		}

		for (list<char*>::iterator l = MobList.begin(); l != MobList.end(); ++l)
		{
			if (strncmp(*l, pList[i].Follower.MobName, strlen(pList[i].Leader.MobName)) == 0)
				Follower = 0;
		}

		if (Follower)
		{
			STRUCT_MOB *MOB = &pList[i].Follower;

			fprintf(fp, "MobName: %s\r\n\n", MOB->MobName);

			int count = 0;

			for (int k = 0; k < MAX_CARRY; k++)
			{
				if (MOB->Carry[k].sIndex == 0 || MOB->Carry[k].sIndex == 412 || MOB->Carry[k].sIndex == 413 || MOB->Carry[k].sIndex == 419 || MOB->Carry[k].sIndex == 420)
					continue;

				int price = g_pItemList[MOB->Carry[k].sIndex].Price;

				//if (price < 100000)
				//	continue;


				int chance = 0;

				if (k >= 0 && k <= 7)
					chance = 1000;

				else if (k >= 8 && k <= 11)
					chance = 4;

				else if (k >= 12 && k <= 23)
					chance = 1000;

				else if (k >= 24 && k <= 55)
					chance = 1000;

				else if (k == 56)
					chance = 1;

				else if (k == 57)
					chance = 100;

				else if (k == 58)
					chance = 500;

				else if (k >= 60)
					chance = 2500;

				else if (k == 61 || k == 62)
					chance = 5000;

				else
					chance = 10000;

				fprintf(fp, "%s(%d)(1/%d), ", g_pItemList[MOB->Carry[k].sIndex].Name, MOB->Carry[k].sIndex, chance);

				if (++count % 5 == 0)
					fputs("\r\n", fp);
			}
			fputs("\r\n", fp);
			for (int k = 0; k < MAX_CARRY; k++)
			{
				if (MOB->Carry[k].sIndex == 0 || MOB->Carry[k].sIndex != 419 && MOB->Carry[k].sIndex != 420 && MOB->Carry[k].sIndex != 412 && MOB->Carry[k].sIndex != 413)
					continue;

				int price = g_pItemList[MOB->Carry[k].sIndex].Price;

				//if (price < 100000)
				//	continue;


				int chance = 0;

				if (k >= 0 && k <= 7)
					chance = 1000;

				else if (k >= 8 && k <= 11)
					chance = 4;

				else if (k >= 12 && k <= 23)
					chance = 1000;

				else if (k >= 24 && k <= 55)
					chance = 1000;

				else if (k == 56)
					chance = 1;

				else if (k == 57)
					chance = 100;

				else if (k == 58)
					chance = 500;

				else if (k >= 60)
					chance = 2500;

				else if (k == 61 || k == 62)
					chance = 5000;

				else
					chance = 10000;

				fprintf(fp, "%s(%d)(1/%d), ", g_pItemList[MOB->Carry[k].sIndex].Name, MOB->Carry[k].sIndex, chance);

				if (++count % 5 == 0)
					fputs("\r\n", fp);
			}

			if (count % 5)
				fputs("\r\n", fp);

			fputs("\r\n", fp);

			MobList.push_back(MOB->MobName);
		}

		fclose(fp);
	}
}

void CNPCGenerator::LevelList()
{
	list<char*> MobList;

	for (int i = 0; i < NumList; i++)
	{
		int Leader = 1;
		int Follower = 1;

		for (list<char*>::iterator l = MobList.begin(); l != MobList.end(); ++l)
		{
			if (strncmp(*l, pList[i].Leader.MobName, strlen(pList[i].Leader.MobName)) == 0)
				Leader = 0;

			if (strncmp(*l, pList[i].Follower.MobName, strlen(pList[i].Leader.MobName)) == 0)
				Follower = 0;
		}

		if (Leader == 0 && Follower == 0)
			continue;

		char filename[256];

		int j = 0;

		for (j = 0; j < NumRegion; j++)
		{
			if (pList[i].SegmentListX[0] >= pRegion[j].minX && pList[i].SegmentListY[0] >= pRegion[j].minY &&
				pList[i].SegmentListX[0] <= pRegion[j].maxX && pList[i].SegmentListY[0] <= pRegion[j].maxY)
			{
				strcpy(filename, pRegion[j].RegionName);
				break;
			}
		}

		if (j == NumRegion)
			strcpy(filename, "Zona_Desconhecida");

		sprintf(temp, "./LevelList/%s.txt", filename);
		FILE *fp = fopen(temp, "a+");

		if (Leader)
		{
			STRUCT_MOB *MOB = &pList[i].Leader;

			fprintf(fp, "MobName: %s Level:%d\r\n\n", MOB->MobName, MOB->BaseScore.Level);

			fputs("\r\n", fp);

			MobList.push_back(MOB->MobName);
		}

		for (list<char*>::iterator l = MobList.begin(); l != MobList.end(); ++l)
		{
			if (strncmp(*l, pList[i].Follower.MobName, strlen(pList[i].Leader.MobName)) == 0)
				Follower = 0;
		}

		if (Follower)
		{
			STRUCT_MOB *MOB = &pList[i].Follower;

			fprintf(fp, "MobName: %s Level:%d\r\n\n", MOB->MobName, MOB->BaseScore.Level);

			fputs("\r\n", fp);

			MobList.push_back(MOB->MobName);
		}

		fclose(fp);
	}
}




CNPCSummon::CNPCSummon()
{
}

CNPCSummon::~CNPCSummon()
{
}
