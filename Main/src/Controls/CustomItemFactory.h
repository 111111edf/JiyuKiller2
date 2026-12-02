#pragma once

#include "Duilib/UIlib.h"

/// <summary>
/// 复合项/自定义控件的 XML 标签工厂。
/// WindowImplBase::CreateControl 用它把 XML 标签名映射为控件实例；
/// 新增可在 XML 中使用的控件只需在此登记（职责唯一：标签 → 实例）。
/// </summary>
/// <param name="Tag">XML 标签名</param>
/// <returns>控件指针，标签未登记时为 nullptr（交给 duilib 继续处理）</returns>
ui::Control* CreateCustomControl(const std::wstring& Tag);
