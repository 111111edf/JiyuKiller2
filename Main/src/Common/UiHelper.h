#pragma once

#include <Windows.h>

#include <initializer_list>
#include <string>
#include <tuple>
#include <type_traits>

#include "Pages/Pages.h"

DWORD AddChildPage(Page* page, const std::wstring& TitleTextID, bool BackButtonVisible, CustomBaseItem** Out = nullptr, CustomTitleBar** OutTitle = nullptr) {
	auto* Child = new CustomBaseItem(BoxType::TypeListBox);
	auto* Title = new CustomTitleBar;
	if (!Child || !Title) return false;
	Title->SetTitleTextId(TitleTextID);
	Title->SetBackButtonVisible(BackButtonVisible);
	if (Out) *Out = Child;
	if (OutTitle) *OutTitle = Title;
	return page->AddChild(Child, Title);
}
template <class T, class...Args>
T* MakeControl(const std::wstring& Tag, CtrlEvent Event, BoxType boxtype, Args &&... args) {
	T* ret = nullptr;
	if (boxtype == BoxType::None) ret = new T;
	else ret = new T(boxtype);
	const auto tuple = std::forward_as_tuple(std::forward<Args>(args)...);
	// args :
	//   CustomButton    : TitleTextID, btnTitle
	//   CustomSwitch    : TitleTextID. Check
	//   CustomhKeyPanel : TitleTextID. DesthKey
	//   CustomEdit      : TitleTextID. ContentId
	if constexpr (std::is_base_of_v<CustomCommonItem, T>) {
		const std::wstring& TitleTextID = std::get<0>(tuple);
		if (TitleTextID.empty())
			goto Label1;
		ret->SetTitleTextId(TitleTextID);
		ret->SetContentTextId(TitleTextID + L"_CONTENT");
		//ret->SetIcon(L"file='../public/icon/" + Tag + L"'");
	}
Label1:
	if constexpr (std::is_same_v<T, CustomButton>) {
		const std::wstring& btnTitle = std::get<1>(tuple);
		ret->SetButtonTextId(btnTitle);
	}
	else if constexpr (std::is_same_v<T, CustomSwitch>) {
		const bool Check = std::get<1>(tuple);
		ret->Check(Check);
	}
	else if constexpr (std::is_same_v<T, CustomhKeyPanel>) {
		CustomhKey* DesthKey = std::get<1>(tuple);
		ret->SetDesthKey(DesthKey);
	}
	else if constexpr (std::is_same_v<T, CustomEdit>) {
		const std::wstring& ContentId = std::get<1>(tuple);
		ret->SetEditContentTextId(ContentId);
	}
	if (Event) ret->SetEvent(Event);
	ret->SetTag(Tag);
	return ret;
}
/// <summary>
/// 创建控件并添加到父容器
/// </summary>
/// <returns>控件指针</returns>
template <class T, class...Args>
T* AddItem(CustomBaseItem* Parent, const std::wstring& Tag, CtrlEvent Event, BoxType boxtype, Args &&... args) {
	auto* Item = MakeControl<T>(Tag, Event, boxtype, std::forward<Args>(args)...);
	Parent->AddChildControl(Item);
	return Item;
}
/// <summary>
/// 按顺序批量添加初始参数相同的同类控件
/// </summary>
template <class T, class...Args>
void AddItems(CustomBaseItem* Parent, CtrlEvent Event, std::initializer_list<const wchar_t*> Tags, BoxType boxtype, const Args &... args) {
	for (const wchar_t* Tag : Tags) Parent->AddChildControl(MakeControl<T>(Tag, Event, boxtype, Tag, args...));
}
template <class T>
T* AsCtrl(CtrlEventArgs& args, ControlType type) {
	auto* item = (CustomCommonItem*)args.EventCtrl;
	if (!item || item->GetType() != type) return nullptr;
	return (T*)item;
}
template <class F>
bool WithSwitch(CtrlEventArgs& args, F&& f) {
	auto* sw = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
	if (!sw) return false;
	return f(sw->Check());
}
