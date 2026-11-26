#pragma once
#include "Controls/CustomItems.h"
using namespace ui;
class Page {
	friend class PageManager;
protected:
	struct ChildPage {
		ChildPage(CustomTitleBar* titlebar, CustomBaseItem* content, Box* parent)
			: TitleBar(titlebar), Content(content), Parent(parent) {
			if (!TitleBar || !Content || !Parent) return;
			TitleBar->SetParent(Parent);
			Content->SetParent(Parent);
		};
		~ChildPage() {
			if (!TitleBar || !Content || !Parent) return;
			delete TitleBar;
			delete Content;
		}
		CustomTitleBar* TitleBar;
		CustomBaseItem* Content;
		Box*            Parent;
	};
public:
	Page(VBox* pParent, int PageID);
	~Page();

	/// <summary>
	/// 添加子页面
	/// </summary>
	/// <param name="Val">子页面内容指针</param>
	/// <param name="Title">子页面标题栏指针</param>
	/// <returns>子页面索引</returns>
	DWORD AddChild(CustomBaseItem* Val, CustomTitleBar* Title);

	/// <summary>
	/// 通过索引取子页面指针
	/// </summary>
	/// <param name="Index">子页面索引</param>
	/// <returns>子页面指针</returns>
	ChildPage* GetChild(DWORD Index);

	/// <summary>
	/// 查找子页面指针
	/// </summary>
	/// <param name="Val">子页面内容指针</param>
	/// <param name="Title">子页面标题栏指针</param>
	/// <returns>子页面索引</returns>
	DWORD FindChild(CustomBaseItem* Val = nullptr, CustomTitleBar* Title = nullptr);

	/// <summary>
	/// 查找子页面指针
	/// </summary>
	/// <param name="Val">子页面指针</param>
	/// <returns>子页面索引</returns>
	DWORD FindChild(ChildPage* Val);

	/// <summary>
	/// 通过索引移除子页面
	/// </summary>
	/// <param name="Index">子页面索引</param>
	/// <returns>true：成功，false：没有成功</returns>
	bool RemoveChild(DWORD Index);

	/// <summary>
	/// 通过控件指针移除控件
	/// </summary>
	/// <param name="Val">子页面内容指针</param>
	/// <param name="Title">子页面标题栏指针</param>
	/// <returns>true：成功，false：没有成功</returns>
	bool RemoveChild(CustomBaseItem* Val = nullptr, CustomTitleBar* Title = nullptr);

	/// <summary>
	/// 通过控件指针移除控件
	/// </summary>
	/// <param name="Index">子页面指针</param>
	/// <returns>true：成功，false：没有成功</returns>
	bool RemoveChild(ChildPage* Val);

	/// <summary>
	/// 置页面可见性
	/// </summary>
	/// <param name="Val">true：可见，false：不可见</param>
	void SetVisible(bool Val);

	/// <summary>
	/// 取页面可见性
	/// </summary>
	/// <returns>true：可见，false：不可见</returns>
	bool GetVisible() const;

	/// <summary>
	/// 置选项卡标签文本
	/// </summary>
	/// <param name="Text">欲设置的文本</param>
	void SetTabItemText(const std::wstring& Text);

	/// <summary>
	/// 置选项卡标签文本本地化ID
	/// </summary>
	/// <param name="Text">欲设置的文本本地化ID</param>
	void SetTabItemTextId(const std::wstring& Text);

	/// <summary>
	/// 选择子页面
	/// </summary>
	/// <param name="ChildIndex">子页面索引</param>
	void SelectChildPage(DWORD ChildIndex);

	/// <summary>
	/// 取子页面总数
	/// </summary>
	/// <returns>子页面总数</returns>
	DWORD GetChildPageCount();

	/// <summary>
	/// 取选项卡标签指针
	/// </summary>
	/// <returns>选项卡标签指针</returns>
	ListContainerElement* GetTabItem();
protected:
	void _SetVisible(bool Val);
	bool					Visible;
	VBox*					pParent;
	ListContainerElement*	pTabItem;
	Control*				pIcon;
	Label*					pText;
	ULONG_PTR				uFlag;
	DWORD					CurrentChildPage;
	std::vector<ChildPage*>	Childs;
}; 
class PageManager {
public:
	PageManager(ListBox* Tab, VBox* pParent);
	~PageManager();
	
	Page* GetPage(int PageID, bool IsbeDelete = false);
	void SelectPage(int PageID);
	LRESULT HandleMessage(UINT uMsg, WPARAM wParam, LPARAM lParam);
protected:
	bool OnSelect(EventArgs* Arg);

	void Select(Control* SourceItem);

	std::map<int, Page*> Pages;
	std::map<Page*, int> PagesKey;

	VBox* pParent;

	ListBox* pTab;
};