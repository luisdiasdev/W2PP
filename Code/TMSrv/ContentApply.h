/*
 * TMSrv-only content tables (level items and castle quests).
 */

#ifndef W2PP_TMSRV_CONTENTAPPLY_H
#define W2PP_TMSRV_CONTENTAPPLY_H

#include "content/Types.h"

#include <string>

bool ApplyTmsrvContent(const content::Snapshot &snapshot, std::string *error);

#endif
