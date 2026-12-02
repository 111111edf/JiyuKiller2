#pragma once
#include "Duilib/UIlib.h"
using namespace ui;

/* 页面框架
 *
 * 页面与子页面所需的控件全部由 XML 声明（MainWindow 负责按名字取用），
 * 本框架只负责「哪个页面/子页面可见」这一件事，因此不创建、也不销毁任何控件。
 */

/// 页面：一个选项卡 + 若干子页面（每个子页面 = 标题栏 + 内容）
class Page {
public:
	explicit Page(ListContainerElement* TabItem);
	~Page() = default;

	/// <summary>
	/// 添加子页面
	/// </summary>
	/// <param name="TitleBar">子页面标题栏控件</param>
	/// <param name="Content">子页面内容控件</param>
	void AddChild(Control* TitleBar, Control* Content);

	/// <summary>
	/// 选择子页面（只显示该子页面）
	/// </summary>
	/// <param name="ChildIndex">子页面索引</param>
	void SelectChildPage(std::size_t ChildIndex);

	/// <summary>
	/// 取子页面总数
	/// </summary>
	/// <returns>子页面总数</returns>
	std::size_t GetChildPageCount() const;

	/// <summary>
	/// 置页面可见性（可见时只显示当前子页面）
	/// </summary>
	/// <param name="Val">true：可见，false：不可见</param>
	void SetVisible(bool Val);

	/// <summary>
	/// 取选项卡标签指针
	/// </summary>
	/// <returns>选项卡标签指针</returns>
	ListContainerElement* GetTabItem() const;
private:
	struct ChildPage {
		Control* TitleBar = nullptr;
		Control* Content = nullptr;
	};
	std::size_t             CurrentChildPage = 0;
	ListContainerElement*   pTabItem = nullptr;
	std::vector<ChildPage>  Childs;
	bool                    Visible = false;
};

/// 页面管理器：负责页面的创建与切换
class PageManager {
public:
	explicit PageManager(ListBox* Tab);
	~PageManager();

	/// <summary>
	/// 取页面，首次调用时绑定 XML 中的选项卡
	/// </summary>
	/// <param name="PageID">页面ID</param>
	/// <param name="TabItem">XML 中该页面对应的选项卡</param>
	/// <returns>页面指针</returns>
	Page* GetPage(int PageID, ListContainerElement* TabItem);

	/// <summary>
	/// 选择页面
	/// </summary>
	/// <param name="PageID">页面ID</param>
	void SelectPage(int PageID);
protected:
	/// <summary>
	/// 选项卡选中事件
	/// </summary>
	/// <param name="Arg">控件事件</param>
	/// <returns>true：已处理，false：未处理</returns>
	bool OnSelect(EventArgs* Arg);

	/// <summary>
	/// 按选项卡切换页面
	/// </summary>
	/// <param name="SourceItem">被选中的选项卡</param>
	void Select(Control* SourceItem);

	std::map<int, Page*> Pages;
	ListBox* pTab = nullptr;
};
