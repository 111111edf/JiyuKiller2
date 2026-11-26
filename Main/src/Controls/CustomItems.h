#pragma once
#include "Duilib/UIlib.h"
#include "Common/CustomDefines.h"
#include "Core/utils/CustomhKey.h"
#define EVENT(e, t) [this](t m){return this->e(m);}
#define EVENT_VOID(e) [this](){return this->e();}
using namespace ui;
Control* AddSpaceControl(Box* Parent, int Width, int Height);
class CustomBaseItem;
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
};
struct CtrlEventArgs {
	CtrlEventArgs(ControlType EventFrom = ControlType::TypeNone,
				  CustomBaseItem* EventCtrl = nullptr,
				  EventArgs* Msg = nullptr)
				: EventCtrl(EventCtrl)
				, EventFrom(EventFrom)
				, Msg(Msg)
				{ };
	ControlType           EventFrom;
	CustomBaseItem*       EventCtrl;
	EventArgs*            Msg;
};
typedef std::function<bool(CtrlEventArgs& Args)> CtrlEvent;
typedef ButtonTemplate<VBox> ButtonVBox;
typedef ButtonTemplate<HBox> ButtonHBox;
typedef ButtonTemplate<ListBox> ButtonListbox;

typedef CheckBoxTemplate<VBox> CheckVBox;
typedef CheckBoxTemplate<HBox> CheckHBox;
typedef CheckBoxTemplate<ListBox> CheckListbox;
enum class BoxType : unsigned char {
	None,
	TypeBox,           // 不排列
	TypeVBox,          // 纵向排列
	TypeHBox,          // 横向排列
	TypeListBox,       // 列表
	TypeBoxButton,     // 不排列按钮
	TypeVBoxButton,    // 纵向排列按钮
	TypeHBoxButton,    // 横向排列按钮
	TypeListBoxButton, // 列表按钮
	TypeBoxCheck,      // 不排列复选框
	TypeVBoxCheck,     // 纵向排列复选框
	TypeHBoxCheck,     // 横向排列复选框
	TypeListBoxCheck,  // 列表复选框

};
enum InputType : unsigned char {
	All,
	NoNumber,
	NoLatter,
	NoOtherchar
};
class CustomBaseItem {
public:
	CustomBaseItem(BoxType BoxType = BoxType::TypeBox);
	virtual ~CustomBaseItem();

	/// <summary>
	/// 取控件类型
	/// </summary>
	/// <returns>控件类型</returns>
	virtual ControlType GetType();

	/// <summary>
	/// 置控件可见状态
	/// </summary>
	/// <param name="Val">true：可见，false：不可见</param>
	virtual void SetVisible(bool Val);

	/// <summary>
	/// 取控件可见状态
	/// </summary>
	/// <returns>true：可见，false：不可见</returns>
	virtual bool IsVisible();

	/// <summary>
	/// 取主要容器控件指针
	/// </summary>
	/// <returns>主要容器控件指针</returns>
	virtual Box* GetContainerControl();

	/// <summary>
	/// 取主要容器控件指针
	/// </summary>
	/// <returns>主要容器控件指针</returns>
	virtual operator Box* ();

	/// <summary>
	/// 置标志
	/// </summary>
	/// <param name="Val"></param>
	virtual void SetFlag(const ULONG_PTR& Val = NULL);

	/// <summary>
	/// 取标志
	/// </summary>
	/// <returns>标志</returns>
	virtual ULONG_PTR GetFlag() const;

	/// <summary>
	/// 置文本标记
	/// </summary>
	/// <param name="Val">字符串</param>
	virtual void SetTag(const std::wstring& Val = L"");

	/// <summary>
	/// 取文本标记
	/// </summary>
	/// <returns>文本标记</returns>
	virtual std::wstring GetTag() const;

	/// <summary>
	/// 添加控件
	/// </summary>
	/// <param name="Val">控件指针</param>
	/// <returns>控件索引</returns>
	virtual DWORD AddChildControl(CustomBaseItem* Val);

	/// <summary>
	/// 通过索引取控件指针
	/// </summary>
	/// <param name="ControlID">控件索引</param>
	/// <returns>控件指针</returns>
	virtual CustomBaseItem* GetChildControl(DWORD Index);

	/// <summary>
	/// 置父组件
	/// </summary>
	/// <param name="Val">父组件指针</param>
	/// <returns>true：成功，false：没有成功</returns>
	virtual bool SetParent(Box* Val);

	/// <summary>
	/// 查找控件指针
	/// </summary>
	/// <param name="Val">控件指针</param>
	/// <returns>控件索引</returns>
	virtual DWORD FindChildControl(CustomBaseItem* Val);

	/// <summary>
	/// 通过控件指针移除控件
	/// </summary>
	/// <param name="Val">控件指针</param>
	/// <returns>true：成功，false：没有成功</returns>
	virtual bool RemoveChildControl(CustomBaseItem* Val);

	/// <summary>
	/// 通过索引移除控件
	/// </summary>
	/// <param name="Index">控件索引</param>
	/// <returns>true：成功，false：没有成功</returns>
	virtual bool RemoveChildControl(DWORD Index);

	/// <summary>
	/// 移除末尾的控件
	/// </summary>
	/// <returns>true：成功，false：没有成功</returns>
	virtual void RemoveEndChildControl();

	/// <summary>
	/// 移除所有控件
	/// </summary>
	/// <returns>true：成功，false：没有成功</returns>
	virtual void ClearChildControl();

	/// <summary>
	/// 取控件总数
	/// </summary>
	/// <returns>控件总数</returns>
	virtual DWORD GetChildControlCount();

	/// <summary>
	/// 置高度
	/// </summary>
	/// <param name="Val">欲设置的高度，0为自动</param>
	virtual void SetHeight(int Val = 0);

	/// <summary>
	/// 取高度
	/// </summary>
	/// <returns>高度</returns>
	virtual int GetHeight();

	/// <summary>
	/// 取宽度
	/// </summary>
	/// <returns>宽度</returns>
	virtual int GetWidth();

	/// <summary>
	/// 置最大高度
	/// </summary>
	/// <param name="Val">欲设置的最大高度，0为自动</param>
	virtual void SetMaxHeight(int Val = 0);

	/// <summary>
	/// 置最小高度
	/// </summary>
	/// <param name="Val">欲设置的最小高度，0为自动</param>
	virtual void SetMinHeight(int Val = 0);

	/// <summary>
	/// 置样式类型
	/// </summary>
	/// <param name="Val">样式类型</param>
	virtual void SetClass(const std::wstring& Val = L"");

	/// <summary>
	/// 取样式类型
	/// </summary>
	/// <returns>样式类型</returns>
	virtual std::wstring GetClass() const;

	/// <summary>
	/// 置事件
	/// </summary>
	/// <param name="Val">事件</param>
	virtual void SetEvent(CtrlEvent Val);

	/// <summary>
	/// 置边距
	/// </summary>
	/// <param name="Val">边距</param>
	virtual void SetMargin(const UiRect& Val);
protected:
	virtual bool OnEvent(EventArgs* msg);
	ControlType                  Type;
	BoxType                      BoxType_;
	Box*                         pMainContainer = nullptr;
	Box*                         pParentContainer = nullptr;;
	std::vector<CustomBaseItem*> ChildControls;
	std::wstring                 Tag;
	std::wstring                 Class;
	ULONG_PTR                    uFlag = NULL;
	CtrlEvent                    CallBack;
};
class CustomCommonItem : public CustomBaseItem {
public:
	CustomCommonItem(BoxType BoxType = BoxType::TypeHBox);
	virtual ~CustomCommonItem();

	/// <summary>
	/// 置标题
	/// </summary>
	/// <param name="Val">欲设置的标题文本</param>
	virtual void SetTitleText(const std::wstring& Val);

	/// <summary>
	/// 置标题本地化ID
	/// </summary>
	/// <param name="Val">欲设置的标题本地化ID</param>
	virtual void SetTitleTextId(const std::wstring& Val);

	/// <summary>
	/// 取标题
	/// </summary>
	/// <returns>标题</returns>
	virtual std::wstring GetTitleText() const;

	/// <summary>
	/// 置注释内容
	/// </summary>
	/// <param name="Val">欲设置的注释内容文本</param>
	virtual void SetContentText(const std::wstring& Val);

	/// <summary>
	/// 置注释内容本地化ID
	/// </summary>
	/// <param name="Val">欲设置的注释内容本地化ID</param>
	virtual void SetContentTextId(const std::wstring& Val);

	/// <summary>
	/// 取注释内容
	/// </summary>
	/// <returns>注释内容</returns>
	virtual std::wstring GetContentText() const;

	/// <summary>
	/// 置图标
	/// </summary>
	/// <param name="Val">要设置的图标路径</param>
	virtual void SetIcon(const std::wstring& Val);

	/// <summary>
	/// 取图标
	/// </summary>
	/// <returns>图标路径</returns>
	virtual std::wstring GetIcon() const;
protected:
	VBox*    TitleTextContainer;
	Label*   TitleLabel;
	Label*   ContentLabel;
	Control* Icon;
};
class CustomSwitch : public CustomCommonItem {
public:
	CustomSwitch(BoxType BoxType = BoxType::TypeHBox);
	virtual ~CustomSwitch();

	/// <summary>
	/// 置开关选中状态
	/// </summary>
	/// <param name="val">true：打开，false：关闭</param>
	virtual void Check(const bool val);

	/// <summary>
	/// 取开关选中状态
	/// </summary>
	/// <returns>true：打开，false：关闭</returns>
	virtual bool Check();

	/// <summary>
	/// 取开关选中状态
	/// </summary>
	/// <returns>true：打开，false：关闭</returns>
	virtual bool GetCheck();
protected:
	CheckBox* Switch;
	VBox*     SwitchContainer;
};
class CustomButton : public CustomCommonItem {
public:
	CustomButton(BoxType BoxType = BoxType::TypeHBox);
	virtual ~CustomButton();

	/// <summary>
	/// 置按钮文本
	/// </summary>
	/// <param name="Val">欲设置的按钮文本</param>
	virtual void SetButtonText(const std::wstring& Val);

	/// <summary>
	/// 置按钮文本本地化ID
	/// </summary>
	/// <param name="Val">欲设置的按钮文本本地化ID</param>
	virtual void SetButtonTextId(const std::wstring& Val);

	/// <summary>
	/// 取按钮文本
	/// </summary>
	/// <returns>按钮文本</returns>
	virtual std::wstring GetButtonText() const;
protected:
	Button* Button;
	VBox*   ButtonContainer;
};
class CustomhKeyPanel : public CustomCommonItem {
public:
	CustomhKeyPanel(BoxType BoxType = BoxType::TypeHBox);
	virtual ~CustomhKeyPanel();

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
	/// 置标题
	/// </summary>
	/// <param name="Val">欲设置的标题文本</param>
	void SetTitleText(const std::wstring& Val) override;

	/// <summary>
	/// 取消获取焦点
	/// </summary>
	void KillFocus();
protected:
	bool OnKeyDown(EventArgs* Args);

	bool OnEvent(EventArgs* msg);

	void AddDisplayKey(int key);
	// 清除在界面显示的所有快捷键
	void ClearDisplayKey();

	void UpdateDisplayKey();
	// 应用更改
	void ApplyKey();
	// 获取快捷键
	void GetKey();

	void UpdateButtonIcon();

	HBox*       DisplayKeys;
	VBox*       DisplayKeysContainer;
	HBox*       ToolButtons;
	VBox*       ToolButtonsContainer;
	Button*     ButtonClear;
	Button*     ButtonApply;
	Button*     ButtonCancel;
	CustomhKey  hKey;
	CustomhKey* pDesthKey;
	Control*    Space1;
	Control*    Space2;
	bool        IsModifinghKey;
};
class CustomCombo : public CustomCommonItem {
public:
	CustomCombo(BoxType BoxType = BoxType::TypeHBox);
	virtual ~CustomCombo();

	/// <summary>
	/// 置下拉框列表内容
	/// </summary>
	/// <param name="Val">下拉框列表内容</param>
	virtual void SetComboList(const std::vector<std::wstring>& Val);

	/// <summary>
	/// 取下拉框选中的内容索引
	/// </summary>
	/// <returns>下拉框选中的内容索引</returns>
	virtual DWORD GetComboCurSel();

	/// <summary>
	/// 置下拉框选中的内容索引
	/// </summary>
	/// <param name="Val">欲设置的下拉框选中的内容索引</param>
	/// <returns>true：成功，false：失败</returns>
	virtual bool SetComboCurSel(int Val);
protected:
	Combo*   Combo_;
	VBox*    ComboContainer;
	ListBox* ComboList;
};
class CustomEdit : public CustomCommonItem {
public:
	CustomEdit(BoxType BoxType = BoxType::TypeHBox);
	virtual ~CustomEdit();

	/// <summary>
	/// 置输入框文本
	/// </summary>
	/// <param name="Val">欲设置的文本</param>
	virtual void SetEditContentText(const std::wstring& Val);

	/// <summary>
	/// 置输入框文本本地化ID
	/// </summary>
	/// <param name="Val">欲设置的文本本地化ID</param>
	virtual void SetEditContentTextId(const std::wstring& Val);

	/// <summary>
	/// 取输入框文本
	/// </summary>
	/// <returns>输入框文本</returns>
	virtual std::wstring GetEditContentText() const;

	/// <summary>
	/// 置输入方式
	/// </summary>
	/// <param name="Val">欲设置的输入方式</param>
	virtual void SetInputType(EditBoxInputType Val);

	/// <summary>
	/// 设置输入框宽度
	/// </summary>
	/// <param name="Val">宽度</param>
	virtual void SetEditBoxWidth(DWORD Val);
protected:
	RichEdit* Edit;
	VBox*     EditContainer;
};

class CustomTitleBar : public CustomBaseItem {
public:
	CustomTitleBar(BoxType BoxType = BoxType::TypeHBox);
	virtual ~CustomTitleBar();

	virtual void SetBackButtonVisible(bool Val);
	virtual bool GetBackButtonVisible();
	virtual void SetTitle(const std::wstring& Val);
	virtual void SetTitleTextId(const std::wstring& Val);
	virtual std::wstring GetTitle() const;
protected:
	Button*   BackButton;
	Label*    Title;
};
