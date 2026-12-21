#ifndef UI_CONTROL_OPTION_H_
#define UI_CONTROL_OPTION_H_

#pragma once

namespace ui
{

template<typename InheritType = Control>
class UILIB_API OptionTemplate : public CheckBoxTemplate<InheritType>
{
public:
	OptionTemplate();
	~OptionTemplate();
		
	/// 重写父类方法，提供个性化功能，请参考父类声明
	virtual std::wstring GetType() const override;
	virtual void SetWindow(Window* pManager, Box* pParent, bool bInit = true) override;
	virtual void SetAttribute(const std::wstring& strName, const std::wstring& strValue) override;
	virtual void Selected(bool bSelected, bool bTriggerEvent = false) override;
	virtual void Activate() override;

	/**
	 * @brief 获取所属组名称
	 * @return 返回组名称
	 */
	virtual  std::wstring GetGroup() const;

	/**
	 * @brief 设置所属组
	 * @param[in] strGroupName 组名称
	 * @return 无
	 */
	virtual void SetGroup(const std::wstring& strGroupName);

protected:
	std::wstring	m_sGroupName;
};

template<typename InheritType>
OptionTemplate<InheritType>::OptionTemplate() :
    m_sGroupName()
{

}

template<typename InheritType>
OptionTemplate<InheritType>::~OptionTemplate()
{
    if (!m_sGroupName.empty() && this->m_pWindow) this->m_pWindow->RemoveOptionGroup(m_sGroupName, this);
}

template<typename InheritType>
inline std::wstring OptionTemplate<InheritType>::GetType() const
{
	return DUI_CTR_OPTION;
}

template<typename InheritType>
void OptionTemplate<InheritType>::SetWindow(Window* pManager, Box* pParent, bool bInit)
{
    __super::SetWindow(pManager, pParent, bInit);
    if (bInit && !m_sGroupName.empty()) {
        if (this->m_pWindow) this->m_pWindow->AddOptionGroup(m_sGroupName, this);
    }
}

template<typename InheritType>
void OptionTemplate<InheritType>::SetAttribute(const std::wstring& strName, const std::wstring& strValue)
{
    if (strName == _T("group")) SetGroup(strValue);
    else __super::SetAttribute(strName, strValue);
}

template<typename InheritType>
void OptionTemplate<InheritType>::Selected(bool bSelected, bool bTriggerEvent)
{
    //if( m_bSelected == bSelected ) return;
    this->m_bSelected = bSelected;

    // 下面的组内反选和 kEventSelect/kEventUnSelect 通知都会同步触发业务回调，
    // 回调里可能销毁本控件或整个窗口（例如菜单项回调弹出模态对话框期间菜单被关闭）。
    // 先取弱引用，每次回调返回后检查；已释放则立即返回，不能再访问 this（崩溃点在末尾 Invalidate）。
    std::weak_ptr<nbase::WeakFlag> weakFlag = this->GetWeakFlag();

    if (this->m_pWindow != NULL) {
        if (this->m_bSelected) {
            if (!m_sGroupName.empty()) {
                std::vector<Control*>* aOptionGroup = this->m_pWindow->GetOptionGroup(m_sGroupName);
                ASSERT(aOptionGroup);
                if (aOptionGroup) {
                    // 拷贝一份再遍历：回调可能增删同组控件，导致原 vector 迭代器失效
                    std::vector<Control*> optionGroup = *aOptionGroup;
                    for (auto it = optionGroup.begin(); it != optionGroup.end(); it++) {
                        Control* pItem = *it;
                        if (pItem == NULL || pItem == this) continue;
                        // 反选回调可能销毁/移出同组控件或整个窗口，调用前确认目标仍在组内
                        std::vector<Control*>* pCurGroup = this->m_pWindow ? this->m_pWindow->GetOptionGroup(m_sGroupName) : NULL;
                        if (pCurGroup == NULL) return;
                        bool bStillInGroup = false;
                        for (auto cur = pCurGroup->begin(); cur != pCurGroup->end(); ++cur) {
                            if (*cur == pItem) { bStillInGroup = true; break; }
                        }
                        if (!bStillInGroup) continue;
                        static_cast<OptionTemplate<InheritType>*>(pItem)->Selected(false, bTriggerEvent);
                        if (weakFlag.expired()) return;
                    }
                }
            }

            if (bTriggerEvent) {
                this->m_pWindow->SendNotify(this, kEventSelect);
                if (weakFlag.expired()) return;
            }
        }
        else {
            if (bTriggerEvent) {
                this->m_pWindow->SendNotify(this, kEventUnSelect);
                if (weakFlag.expired()) return;
            }
        }
    }

    this->Invalidate();
}

template<typename InheritType>
void OptionTemplate<InheritType>::Activate()
{
    // ButtonTemplate::Activate 会同步派发 kEventClick 回调，回调里可能销毁本控件
    std::weak_ptr<nbase::WeakFlag> weakFlag = this->GetWeakFlag();
    ButtonTemplate<InheritType>::Activate();
    if (weakFlag.expired()) return;
    if (!this->IsActivatable()) return;
    Selected(true, true);
}

template<typename InheritType>
std::wstring OptionTemplate<InheritType>::GetGroup() const
{
    return m_sGroupName;
}

template<typename InheritType>
void OptionTemplate<InheritType>::SetGroup(const std::wstring& strGroupName)
{
    if (strGroupName.empty()) {
        if (m_sGroupName.empty()) return;
        if (this->m_pWindow) this->m_pWindow->RemoveOptionGroup(m_sGroupName, this);
        m_sGroupName.clear();
    }
    else {
        if (m_sGroupName == strGroupName) return;
        if (!m_sGroupName.empty() && this->m_pWindow) this->m_pWindow->RemoveOptionGroup(m_sGroupName, this);
        m_sGroupName = strGroupName;
        if (this->m_pWindow) this->m_pWindow->AddOptionGroup(m_sGroupName, this);
    }

    Selected(this->m_bSelected, true);
}

typedef OptionTemplate<Control> Option;
typedef OptionTemplate<Box> OptionBox;

}

#endif // UI_CONTROL_OPTION_H_
