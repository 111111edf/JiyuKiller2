#pragma once

#include "Duilib/UIlib.h"

// 界面文本本地化：id 在 resources/lang/*.ini 中定义
#define _TT(x) (ui::MutiLanSupport::GetInstance()->GetStringViaID(x))
