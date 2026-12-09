#pragma once
#include "build.h"
#include "Base/thread/thread_Manager.h"
using namespace nbase;
class MainThread : public FrameworkThread {
public:
    MainThread() : FrameworkThread("MainThread") {}
    virtual ~MainThread() {}
protected:
    virtual void Init() override;
    virtual void Cleanup() override;
};
