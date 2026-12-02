#pragma once

#include <functional>
#include <string>
#include <utility>

#include "Controls/CustomItems.h"

/// <summary>
/// 取复合项事件来源并转成具体复合项类型
/// </summary>
/// <param name="Args">复合项事件参数</param>
/// <param name="Type">期望的复合项类型</param>
/// <returns>复合项指针，类型不符时为 nullptr</returns>
template <class T>
T* AsCtrl(CtrlEventArgs& Args, ControlType Type) {
	if (!Args.EventCtrl || Args.EventCtrl->GetItemType() != Type) return nullptr;
	return dynamic_cast<T*>(Args.EventCtrl->GetControl());
}

/// <summary>
/// 开关项事件处理：取开关状态后执行处理函数
/// </summary>
/// <param name="Args">复合项事件参数</param>
/// <param name="f">处理函数，入参为开关状态</param>
/// <returns>处理函数的返回值，事件来源不是开关项时为 false</returns>
template <class F>
bool WithSwitch(CtrlEventArgs& Args, F&& f) {
	auto* Switch = AsCtrl<CustomSwitch>(Args, TypeCustomSwitch);
	if (!Switch) return false;
	return f(Switch->Check());
}

/// <summary>
/// 代码动态创建复合项并挂到容器（用于数据驱动的列表项；静态界面请写在 XML 中）
/// </summary>
/// <param name="Parent">父容器</param>
/// <param name="Event">事件回调，默认为空</param>
/// <param name="CtorArgs">复合项构造参数</param>
/// <returns>复合项指针</returns>
template <class ItemT, class... Args>
ItemT* AddCustomItem(Box* Parent, CtrlEvent Event, Args&&... CtorArgs) {
	auto* Item = new ItemT(std::forward<Args>(CtorArgs)...);
	if (!Item) return nullptr;
	if (Parent) Parent->Add(Item);
	if (Event) Item->SetEvent(Event);
	return Item;
}
