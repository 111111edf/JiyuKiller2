#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include "Duilib/UIlib.h"
#include "Core/utils/CustomhKey.h"

#define EVENT(e, t) [this](t m){return this->e(m);}
#define EVENT_VOID(e) [this](){return this->e();}

using namespace ui;

/* 复合项（CompositeItem）
 *
 * 复合项是「由多个 duilib 控件组合而成、对外表现为一个控件」的组件：
 *   - 自身直接派生自 duilib 的容器（HBox/VBox/Box/ListBox/ButtonTemplate/CheckBoxTemplate…），
 *     因此天然位于 duilib 控件树中：布局、绘制、可见性、子控件管理全部复用 duilib 实现；
 *   - 内部子控件在构造时组合出来，子控件归属 duilib 容器（Box 负责销毁），不再自行维护子控件列表；
 *   - 只额外承担「复合项」自己的职责：运行期类型标识、事件回调转发、XML 属性解析。
 *
 * 复合项即可写在 XML 中（标签名见下方 DUI_CTR_CUSTOM_* 宏），也可在代码中直接 new。
 * 语法糖说明：代码中若需要「整行可选/可点」的复合容器，用下方 CustomCheckVBox / CustomButtonVBox 等别名。
 */

/// 复合项类型：事件回调中用于识别事件来源
enum ControlType : unsigned char {
	TypeNone,
	TypeCustomBaseItem,
	TypeCustomCommonItem,
	TypeCustomSwitch,
	TypeCustomButton,
	TypeCustomhKeyPanel,
	TypeCustomCombo,
	TypeCustomEdit,
	TypeCustomTitleBar,
	TypeCustomListItem,
};

class CustomItem;

/// 复合项事件参数
struct CtrlEventArgs {
	CtrlEventArgs(ControlType EventFrom = ControlType::TypeNone,
				  CustomItem* EventCtrl = nullptr,
				  EventArgs* Msg = nullptr,
				  void* param1 = nullptr,
				  void* param2 = nullptr,
				  DWORD eventtype = NULL)
				: EventFrom(EventFrom)
				, EventCtrl(EventCtrl)
				, Msg(Msg)
				, Param1(param1)
				, Param2(param2)
				, Eventtype(eventtype)
				{ };
	ControlType		EventFrom; // 事件来源的复合项类型
	CustomItem*		EventCtrl; // 事件来源的复合项
	EventArgs*		Msg;       // duilib 原始控件事件
	DWORD			Eventtype; // 类型（ 0 为默认）
	void*			Param1;	   // 参数1
	void*			Param2;	   // 参数2
	/// <summary>
	/// 取事件来源控件（读取 name、dataid 等 duilib 控件属性）
	/// </summary>
	/// <returns>控件指针，事件来源无效时为 nullptr</returns>
	Control* GetControl() const;
};
typedef std::function<bool(CtrlEventArgs& Args)> CtrlEvent;

/// 复合项的公共契约。
/// 只描述复合项共有的运行时信息与事件转发；控件/布局/子控件等一切控件行为都由 duilib 基类提供。
class CustomItem {
public:
	virtual ~CustomItem() = default;
	/// <summary>
	/// 取复合项类型
	/// </summary>
	/// <returns>复合项类型</returns>
	ControlType GetItemType() const { return ItemType; }
	/// <summary>
	/// 取自身控件指针（多继承下用于取回 duilib 控件接口）
	/// </summary>
	/// <returns>控件指针</returns>
	virtual Control* GetControl() = 0;
	virtual const Control* GetControl() const = 0;
	/// <summary>
	/// 置事件回调
	/// </summary>
	/// <param name="Val">事件回调</param>
	void SetEvent(CtrlEvent Val) { CallBack = std::move(Val); }
	/// <summary>
	/// 置标志（进程 ID 等整型负载）
	/// </summary>
	/// <param name="Val">标志</param>
	void SetFlag(ULONG_PTR Val) { uFlag = Val; }
	/// <summary>
	/// 取标志
	/// </summary>
	/// <returns>标志</returns>
	ULONG_PTR GetFlag() const { return uFlag; }
protected:
	/// <summary>
	/// 把 duilib 控件事件转发给事件回调
	/// </summary>
	/// <param name="Msg">duilib 控件事件</param>
	/// <returns>true：已处理，false：未处理</returns>
	bool Dispatch(EventArgs* Msg);

	ControlType	ItemType = ControlType::TypeNone;
	CtrlEvent	CallBack;
	ULONG_PTR	uFlag = 0;
	bool		Enabled = true;
};

namespace custom_item_detail {
	template <class T, class = void>
	struct HasAttachClick : std::false_type { };
	template <class T>
	struct HasAttachClick<T, std::void_t<decltype(std::declval<T&>().AttachClick(std::declval<const EventCallback&>()))>> : std::true_type { };

	template <class T, class = void>
	struct HasAttachSelect : std::false_type { };
	template <class T>
	struct HasAttachSelect<T, std::void_t<decltype(std::declval<T&>().AttachSelect(std::declval<const EventCallback&>()))>> : std::true_type { };

	template <class T, class = void>
	struct HasAttachUnSelect : std::false_type { };
	template <class T>
	struct HasAttachUnSelect<T, std::void_t<decltype(std::declval<T&>().AttachUnSelect(std::declval<const EventCallback&>()))>> : std::true_type { };
}

/// 通用复合容器：自身就是 duilib 的 BoxT。
/// BoxT 为 duilib 容器类型：Box/VBox/HBox/ListBox/ButtonTemplate<VBox>/CheckBoxTemplate<VBox> 等，
/// 因此 BoxType 的能力（排列方向、按钮容器、复选容器、列表）由模板参数表达，不再需要运行期枚举。
template <class BoxT>
class CustomBaseItem : public BoxT, public CustomItem {
public:
	CustomBaseItem() {
		ItemType = ControlType::TypeCustomBaseItem;
		this->SetMargin(UiRect(8, 8, 8, 0));
		// 容器本身可选/可点时，把 duilib 事件转发给复合项回调
		if constexpr (custom_item_detail::HasAttachSelect<BoxT>::value && custom_item_detail::HasAttachUnSelect<BoxT>::value) {
			this->AttachSelect(EVENT(OnItemEvent, EventArgs*));
			this->AttachUnSelect(EVENT(OnItemEvent, EventArgs*));
		}
		else if constexpr (custom_item_detail::HasAttachClick<BoxT>::value) {
			this->AttachClick(EVENT(OnItemEvent, EventArgs*));
		}
	}
	inline virtual ~CustomBaseItem() override = default;
	inline Control* GetControl() override { return this; }
	inline const Control* GetControl() const override { return this; }
	/// <summary>
	/// duilib 控件事件入口。
	/// 没有通过 SetEvent 订阅时返回 true（不消费事件）：事件分发器（CEventSource）
	/// 遇到回调返回 false 会停止后续回调，直接 Attach 到本控件的同类型事件就永远收不到。
	/// </summary>
	/// <param name="Args">duilib 控件事件</param>
	/// <returns>true：继续传递；false：已消费</returns>
	inline bool OnItemEvent(EventArgs* Args) { return CallBack ? Dispatch(Args) : true; }
	/// <summary>
	/// 置控件启用状态
	/// </summary>
	/// <param name="Val">true：启用，false：禁用</param>
	inline virtual void SetEnabled(bool bEnabled) override {
		Control::SetEnabled(bEnabled);
		UpdateEnabled();
	}
protected:
	virtual void UpdateEnabled() { };
};

typedef LabelTemplate<VBox>  LabelVBox;
typedef LabelTemplate<HBox>  LabelHBox;
typedef LabelTemplate<ListBox> LabelListbox;

typedef ButtonTemplate<VBox>  ButtonVBox;
typedef ButtonTemplate<HBox>  ButtonHBox;
typedef ButtonTemplate<ListBox> ButtonListbox;

typedef CheckBoxTemplate<VBox>  CheckVBox;
typedef CheckBoxTemplate<HBox>  CheckHBox;
typedef CheckBoxTemplate<ListBox> CheckListbox;

/* 通用复合容器的常用形态（模板参数即 duilib 容器类型） */
typedef CustomBaseItem<Box>          CustomBox;
typedef CustomBaseItem<VBox>         CustomVBox;
typedef CustomBaseItem<HBox>         CustomHBox;
typedef CustomBaseItem<ListBox>      CustomListBox;
typedef CustomBaseItem<ButtonVBox>   CustomButtonVBox;
typedef CustomBaseItem<ButtonHBox>   CustomButtonHBox;
typedef CustomBaseItem<CheckVBox>    CustomCheckVBox;
typedef CustomBaseItem<CheckHBox>    CustomCheckHBox;
typedef CustomBaseItem<CheckListbox> CustomCheckListBox;

/// 复合项 XML 标签
#define DUI_CTR_CUSTOM_COMMONITEM		L"CustomCommonItem"
#define DUI_CTR_CUSTOM_SWITCH			L"CustomSwitch"
#define DUI_CTR_CUSTOM_BUTTON			L"CustomButton"
#define DUI_CTR_CUSTOM_HKEYPANEL		L"CustomhKeyPanel"
#define DUI_CTR_CUSTOM_COMBO			L"CustomCombo"
#define DUI_CTR_CUSTOM_EDIT				L"CustomEdit"
#define DUI_CTR_CUSTOM_TITLEBAR			L"CustomTitleBar"
#define DUI_CTR_CUSTOM_LISTITEM			L"CustomListItem"

/* 具有「图标 + 标题 + 说明」外观的复合项基类，所有可配置功能项都基于它 */
class CustomCommonItem : public CustomBaseItem<HBox> {
public:
	CustomCommonItem();
	~CustomCommonItem() override = default;
	/// <summary>
	/// 置标题
	/// </summary>
	/// <param name="Val">欲设置的标题文本</param>
	void SetTitleText(const std::wstring& Val);
	/// <summary>
	/// 置标题本地化ID
	/// </summary>
	/// <param name="Val">欲设置的标题本地化ID</param>
	void SetTitleTextId(const std::wstring& Val);
	/// <summary>
	/// 取标题
	/// </summary>
	/// <returns>标题</returns>
	std::wstring GetTitleText() const;
	/// <summary>
	/// 置注释内容
	/// </summary>
	/// <param name="Val">欲设置的注释内容文本</param>
	void SetContentText(const std::wstring& Val);
	/// <summary>
	/// 置注释内容本地化ID
	/// </summary>
	/// <param name="Val">欲设置的注释内容本地化ID</param>
	void SetContentTextId(const std::wstring& Val);
	/// <summary>
	/// 取注释内容
	/// </summary>
	/// <returns>注释内容</returns>
	std::wstring GetContentText() const;
	/// <summary>
	/// 置图标
	/// </summary>
	/// <param name="Val">要设置的图标路径</param>
	void SetIcon(const std::wstring& Val);
	/// <summary>
	/// 取图标
	/// </summary>
	/// <returns>图标路径</returns>
	std::wstring GetIcon() const;
	/// <summary>
	/// 置 XML 属性
	/// </summary>
	/// <param name="Name">属性名</param>
	/// <param name="Value">属性值</param>
	void SetAttribute(const std::wstring& Name, const std::wstring& Value) override;
protected:
	virtual void UpdateEnabled() override;
	VBox*    TitleTextContainer;
	Label*   TitleLabel;
	Label*   ContentLabel;
	Control* Icon;
};

/// 开关项：标题 + 说明 + 开关
class CustomSwitch : public CustomCommonItem {
public:
	CustomSwitch();
	~CustomSwitch() override = default;
	/// <summary>
	/// 置开关选中状态
	/// </summary>
	/// <param name="Val">true：打开，false：关闭</param>
	void Check(const bool Val);
	/// <summary>
	/// 取开关选中状态
	/// </summary>
	/// <returns>true：打开，false：关闭</returns>
	bool Check();
	/// <summary>
	/// 取开关选中状态
	/// </summary>
	/// <returns>true：打开，false：关闭</returns>
	bool GetCheck();
	/// <summary>
	/// 置 XML 属性
	/// </summary>
	/// <param name="Name">属性名</param>
	/// <param name="Value">属性值</param>
	void SetAttribute(const std::wstring& Name, const std::wstring& Value) override;
protected:
	virtual void UpdateEnabled() override;
	CheckBox* Switch;
	VBox*     SwitchContainer;
};

/// 按钮项：标题 + 说明 + 按钮
class CustomButton : public CustomCommonItem {
public:
	CustomButton();
	~CustomButton() override = default;
	/// <summary>
	/// 置按钮文本
	/// </summary>
	/// <param name="Val">欲设置的按钮文本</param>
	void SetButtonText(const std::wstring& Val);
	/// <summary>
	/// 置按钮文本本地化ID
	/// </summary>
	/// <param name="Val">欲设置的按钮文本本地化ID</param>
	void SetButtonTextId(const std::wstring& Val);
	/// <summary>
	/// 取按钮文本
	/// </summary>
	/// <returns>按钮文本</returns>
	std::wstring GetButtonText() const;
	/// <summary>
	/// 置 XML 属性
	/// </summary>
	/// <param name="Name">属性名</param>
	/// <param name="Value">属性值</param>
	void SetAttribute(const std::wstring& Name, const std::wstring& Value) override;
protected:
	virtual void UpdateEnabled() override;
	Button*			Button;
	VBox*			ButtonContainer;
};

/// 热键项：标题 + 热键按键序列 + 编辑/清除/取消/应用按钮
class CustomhKeyPanel : public CustomCommonItem {
public:
	CustomhKeyPanel();
	~CustomhKeyPanel() override = default;
	/// <summary>
	/// 置接收修改的热键对象指针
	/// </summary>
	/// <param name="Dest">接收修改的热键对象指针</param>
	/// <returns>true：成功，false：失败</returns>
	bool SetDesthKey(CustomhKey* Dest);
	/// <summary>
	/// 取接收修改的热键对象指针
	/// </summary>
	/// <returns>接收修改的热键对象指针</returns>
	CustomhKey* GetDesthKey() const;
	/// <summary>
	/// 取消获取焦点（结束热键录入并放弃未应用的修改）
	/// </summary>
	void KillFocus();
protected:
	virtual void UpdateEnabled() override;
	/// <summary>
	/// 冒泡的按键事件：录入热键
	/// </summary>
	/// <param name="Args">按键事件</param>
	/// <returns>true：已处理，false：未处理</returns>
	bool OnKeyDown(EventArgs* Args);
	/// <summary>
	/// 内部按钮事件
	/// </summary>
	/// <param name="Msg">控件事件</param>
	/// <returns>true：已处理，false：未处理</returns>
	bool OnButtonEvent(EventArgs* Msg);
	/// <summary>
	/// 添加快捷键
	/// </summary>
	/// <param name="Key">键代码</param>
	void AddDisplayKey(int Key);
	/// <summary>
	/// 清除在界面显示的所有快捷键
	/// </summary>
	void ClearDisplayKey();
	/// <summary>
	/// 更新显示快捷键
	/// </summary>
	void UpdateDisplayKey();
	/// <summary>
	/// 提交快捷键的更改
	/// </summary>
	void ApplyKey();
	/// <summary>
	/// 取回绑定目标快捷键内容
	/// </summary>
	void GetKey();
	/// <summary>
	/// 更新操作按钮的图标
	/// </summary>
	void UpdateButtonIcon();

	HBox*			DisplayKeys;
	VBox*			DisplayKeysContainer;
	HBox*			ToolButtons;
	VBox*			ToolButtonsContainer;
	Button*			ButtonClear;
	Button*			ButtonApply;
	Button*			ButtonCancel;
	CustomhKey		hKey;
	CustomhKey*		pDesthKey;
	Control*		Space1;
	Control*		Space2;
	bool			IsModifinghKey;
};

/// 下拉框项：标题 + 说明 + 下拉框
class CustomCombo : public CustomCommonItem {
public:
	CustomCombo();
	~CustomCombo() override = default;
	/// <summary>
	/// 置下拉框列表内容
	/// </summary>
	/// <param name="Val">下拉框列表内容</param>
	void SetComboList(const std::vector<std::wstring>& Val);
	/// <summary>
	/// 置下拉框列表内容（本地化文本，按空格分隔）
	/// </summary>
	/// <param name="TextId">本地化ID</param>
	void SetComboListId(const std::wstring& TextId);
	/// <summary>
	/// 取下拉框选中的内容索引
	/// </summary>
	/// <returns>下拉框选中的内容索引</returns>
	DWORD GetComboCurSel();
	/// <summary>
	/// 置下拉框选中的内容索引
	/// </summary>
	/// <param name="Val">欲设置的下拉框选中的内容索引</param>
	/// <returns>true：成功，false：失败</returns>
	bool SetComboCurSel(int Val);
	/// <summary>
	/// 置 XML 属性
	/// </summary>
	/// <param name="Name">属性名</param>
	/// <param name="Value">属性值</param>
	void SetAttribute(const std::wstring& Name, const std::wstring& Value) override;
protected:
	virtual void UpdateEnabled() override;

	Combo*		Combo_;
	VBox*		ComboContainer;
	ListBox*	ComboList;
};

/// 输入框项：标题 + 说明 + 输入框
class CustomEdit : public CustomCommonItem {
public:
	CustomEdit();
	~CustomEdit() override = default;
	/// <summary>
	/// 置输入框文本
	/// </summary>
	/// <param name="Val">欲设置的文本</param>
	void SetEditContentText(const std::wstring& Val);
	/// <summary>
	/// 置输入框文本本地化ID
	/// </summary>
	/// <param name="Val">欲设置的文本本地化ID</param>
	void SetEditContentTextId(const std::wstring& Val);
	/// <summary>
	/// 取输入框文本
	/// </summary>
	/// <returns>输入框文本</returns>
	std::wstring GetEditContentText() const;
	/// <summary>
	/// 置输入方式
	/// </summary>
	/// <param name="Val">欲设置的输入方式</param>
	void SetInputType(EditBoxInputType Val);
	/// <summary>
	/// 设置输入框宽度
	/// </summary>
	/// <param name="Val">宽度</param>
	void SetEditBoxWidth(DWORD Val);
	/// <summary>
	/// 设置光标绘制位置（RichEdit 自绘光标，单位像素；默认 2,2）
	/// </summary>
	/// <param name="X">横坐标</param>
	/// <param name="Y">纵坐标</param>
	void SetCaretPos(int X, int Y);
	/// <summary>
	/// 置 XML 属性
	/// </summary>
	/// <param name="Name">属性名</param>
	/// <param name="Value">属性值</param>
	void SetAttribute(const std::wstring& Name, const std::wstring& Value) override;
protected:
	virtual void UpdateEnabled() override;

	RichEdit* Edit;
	VBox*     EditContainer;
};

/// 标题栏项：返回按钮 + 标题（其余控件可由 XML 子标签追加到后面）
class CustomTitleBar : public CustomBaseItem<HBox> {
public:
	CustomTitleBar();
	~CustomTitleBar() override = default;
	/// <summary>
	/// 置返回按钮可见状态
	/// </summary>
	/// <param name="Val">true：可见，false：不可见</param>
	void SetBackButtonVisible(bool Val);
	/// <summary>
	/// 取返回按钮可见状态
	/// </summary>
	/// <returns>true：可见，false：不可见</returns>
	bool GetBackButtonVisible();
	/// <summary>
	/// 置标题文本
	/// </summary>
	/// <param name="Val">欲设置的标题文本</param>
	void SetTitle(const std::wstring& Val);
	/// <summary>
	/// 置标题本地化ID
	/// </summary>
	/// <param name="Val">欲设置的标题本地化ID</param>
	void SetTitleTextId(const std::wstring& Val);
	/// <summary>
	/// 取标题文本
	/// </summary>
	/// <returns>标题文本</returns>
	std::wstring GetTitle() const;
	/// <summary>
	/// 置 XML 属性
	/// </summary>
	/// <param name="Name">属性名</param>
	/// <param name="Value">属性值</param>
	void SetAttribute(const std::wstring& Name, const std::wstring& Value) override;
protected:
	virtual void UpdateEnabled() override;

	Button*		BackButton;
	Label*		Title;
};

/// 单行列表项（悬停该控件时在最右边显示删除、编辑按钮，单击删除按钮后删除自身，单击编辑按钮可以编辑内容）
/// 行本身是可选中的（Selected/IsSelected 是行选择状态），内嵌 CheckIcon 是独立的复选检查框
/// （SetCheckIconStatus/GetCheckIconStatus），两者互不联动，由使用方按需分别设置。
class CustomListItem : public CustomBaseItem<CheckHBox> {
public:
	CustomListItem();
	~CustomListItem() override = default;
	/// <summary>
	/// 进入编辑
	/// </summary>
	/// <returns>true：成功，false：未成功</returns>
	bool DoEdit();
	/// <summary>
	/// 应用编辑
	/// </summary>
	void ApplyEdit();
	/// <summary>
	/// 退出编辑
	/// </summary>
	void RemoveEdit();
	/// <summary>
	/// 置输入框焦点
	/// </summary>
	void FocusEdit();
	/// <summary>
	/// 是否在编辑状态
	/// </summary>
	/// <returns>true：是，false：不是</returns>
	bool IsDoingEdit();
	/// <summary>
	/// 置编辑提交回调（CtrlEvent）：输入框失去焦点时调用。
	/// 事件来源是本组件（CtrlEventArgs::EventCtrl），输入框当前文本放在 Param1（const std::wstring*）；
	/// 返回 true 应用（写回行文本并销毁输入框），返回 false 丢弃本次编辑
	/// （不写回行文本，输入框保留、内容不变，可继续编辑，需要时调用 FocusEdit 取回焦点）
	/// </summary>
	/// <param name="Val">回调，传空则恢复默认行为（失去焦点即放弃编辑）</param>
	void SetEditCommitCallback(CtrlEvent Val);
	/// <summary>
	/// 置删除回调（CtrlEvent）：点击删除按钮时先调用，决定是否允许删除。
	/// 事件来源是本组件（CtrlEventArgs::EventCtrl）；返回 true 允许删除（默认行为），返回 false 取消删除。
	/// 回调里如果已把本项从父容器移除，本组件不再重复移除。
	/// </summary>
	/// <param name="Val">回调，传空则点击删除按钮直接删除</param>
	void SetDeleteCallback(CtrlEvent Val);
	/// <summary>
	/// 置复选框显示状态
	/// </summary>
	/// <param name="Val">true：显示，false：隐藏</param>
	void SetCheckIconVisible(bool Val);
	/// <summary>
	/// 取复选框显示状态
	/// </summary>
	/// <returns>true：显示，false：隐藏</returns>
	bool GetCheckIconVisible() const;
	/// <summary>
	/// 置复选框选中状态
	/// </summary>
	/// <param name="Val">true：选中，false：未选中</param>
	void SetCheckIconStatus(bool Val);
	/// <summary>
	/// 取复选框选中状态
	/// </summary>
	/// <returns>true：选中，false：未选中</returns>
	bool GetCheckIconStatus() const;
	/// <summary>
	/// 置启用单项工具按钮
	/// </summary>
	/// <param name="Val">true：启用，false：不启用</param>
	void SetEnableToolButton(bool Val);
	/// <summary>
	/// 取启用单项工具按钮
	/// </summary>
	/// <returns>true：启用，false：不启用</returns>
	bool GetEnableToolButton() const;
	/// <summary>
	/// 置文本
	/// </summary>
	/// <param name="strText">文本</param>
	void SetTitleText(const std::wstring& strText);
	/// <summary>
	/// 置文本本地化ID
	/// </summary>
	/// <param name="strText">文本本地化ID</param>
	void SetTitleTextId(const std::wstring& strText);
	/// <summary>
	/// 取文本
	/// </summary>
	/// <returns>文本</returns>
	std::wstring GetTitleText() const;
protected:
	/// <summary>
	/// 【内部】置工具按钮显示状态
	/// </summary>
	/// <param name="Val">true：显示，false：隐藏</param>
	void SetToolButtonVisible(bool Val);
	/// <summary>
	/// 【内部】鼠标移入移出事件
	/// </summary>
	/// <param name="Msg">控件消息</param>
	/// <returns>true：已处理，false：未处理</returns>
	bool OnMouseEvent(EventArgs* Msg);
	/// <summary>
	/// 【内部】按钮被单击事件
	/// </summary>
	/// <param name="Msg">控件消息</param>
	/// <returns>true：已处理，false：未处理</returns>
	bool OnButtonEvent(EventArgs* Msg);
	/// <summary>
	/// 【内部】输入框事件
	/// </summary>
	/// <param name="Msg">控件消息</param>
	/// <returns>true：已处理，false：未处理</returns>
	bool OnEditEvent(EventArgs* Msg);
	virtual void UpdateEnabled() override;
	virtual bool MouseEnter(EventArgs& msg) override;
	virtual bool MouseLeave(EventArgs& msg) override;
	bool		EnableToolButton;
	bool		EnableCheckIcon;
	RichEdit*	Edit;
	Label*		Title;
	CheckBox*	CheckIcon;
	Button*		EditButton;
	Button*		DeleteButton;
	CtrlEvent	EditCommitCallback_;
	CtrlEvent	DeleteCallback_;
};
