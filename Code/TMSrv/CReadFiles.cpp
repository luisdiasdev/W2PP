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
