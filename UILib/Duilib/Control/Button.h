#ifndef UI_CONTROL_BUTTON_H_
#define UI_CONTROL_BUTTON_H_

#pragma once

#include <type_traits>

namespace ui {

template<typename InheritType = Control>
class UILIB_API ButtonTemplate : public LabelTemplate<InheritType>
{
public:
    ButtonTemplate();

    /// 重写父类方法，提供个性化功能，请参考父类声明
    virtual std::wstring GetType() const override;
    virtual UIAControlProvider* GetUIAProvider() override;
    virtual void Activate() override;
    virtual void HandleMessage(EventArgs& event) override;
    virtual UINT GetControlFlags() const override;

    /**
     * @brief 设置容器是否响应鼠标操作
     * @param[in] bEnable 该参数对按钮容器无效，按钮容器始终允许子控件响应鼠标操作
     * @return 无
     * @note 按钮容器（继承自 Box 及其派生类）作为容器使用时，其子控件必须先于容器接收输入，
     *       否则容器的鼠标独占会导致子控件（如按钮、复选框、输入框等）无法响应；
     *       不需要响应鼠标的装饰性子控件应通过 mouse="false" 声明。
     */
    virtual void SetMouseChildEnabled(bool bEnable = true);

    /**
        * @brief 绑定鼠标点击处理函数
        * @param[in] callback 要绑定的回调函数
        * @return 无
        */
    void AttachClick(const EventCallback& callback) { this->OnEvent[kEventClick] += callback; }
};

template<typename InheritType>
UINT ui::ButtonTemplate<InheritType>::GetControlFlags() const
{
    return this->IsKeyboardEnabled() && this->IsEnabled() && this->IsAllowTabStop() ? UIFLAG_TABSTOP : UIFLAG_DEFAULT;
}

template<typename InheritType>
ButtonTemplate<InheritType>::ButtonTemplate()
{
    this->m_uTextStyle = DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS | DT_NOCLIP | DT_SINGLELINE;
}

template<typename InheritType>
void ui::ButtonTemplate<InheritType>::SetMouseChildEnabled(bool /*bEnable*/)
{
    if constexpr (std::is_base_of<Box, InheritType>::value) {
        // 按钮容器始终允许子控件参与鼠标命中测试，避免根节点独占输入
        InheritType::SetMouseChildEnabled(true);
    }
}

template<typename InheritType>
void ButtonTemplate<InheritType>::HandleMessage(EventArgs& event)
{
    if (!this->IsMouseEnabled() && event.Type > kEventMouseBegin && event.Type < kEventMouseEnd) {
        if (this->m_pParent != NULL) this->m_pParent->HandleMessageTemplate(event);
        else __super::HandleMessage(event);
        return;
    }
    if (event.Type == kEventKeyDown && event.pSender == this) {
        if (this->IsKeyboardEnabled()) {
            if (event.chKey == VK_SPACE || event.chKey == VK_RETURN) {
                Activate();
                return;
            }
        }
    }
    if (event.Type == kEventInternalMenu) {
        if (this->IsContextMenuUsed()) {
            this->m_pWindow->SendNotify(this, kEventMouseMenu, event.wParam, event.lParam);
        }
        return;
    }

    __super::HandleMessage(event);
}

template<typename InheritType>
inline std::wstring ButtonTemplate<InheritType>::GetType() const
{
    return DUI_CTR_BUTTON;
}

template<typename InheritType>
inline UIAControlProvider* ButtonTemplate<InheritType>::GetUIAProvider()
{
#if defined(ENABLE_UIAUTOMATION)
    if (this->m_pUIAProvider == nullptr)
    {
        this->m_pUIAProvider = static_cast<UIAControlProvider*>(new (std::nothrow) UIAButtonProvider(this));
    }
    return this->m_pUIAProvider;
#else
  return nullptr;
#endif
}

template<typename InheritType>
void ButtonTemplate<InheritType>::Activate()
{
    if (!this->IsActivatable()) return;
    if (this->m_pWindow != NULL) {
        // kEventClick 回调可能销毁本控件或窗口（如关闭窗口、移除控件），返回后先校验再访问 this
        std::weak_ptr<nbase::WeakFlag> weakFlag = this->GetWeakFlag();
        this->m_pWindow->SendNotify(this, kEventClick);
        if (weakFlag.expired()) return;
    }
#if defined(ENABLE_UIAUTOMATION)
    if (this->m_pUIAProvider != nullptr && UiaClientsAreListening())
        UiaRaiseAutomationEvent(this->m_pUIAProvider, UIA_Invoke_InvokedEventId);
#endif
}

typedef ButtonTemplate<Control> Button;
typedef ButtonTemplate<Box> ButtonBox;

}	// namespace ui

#endif // UI_CONTROL_BUTTON_H_