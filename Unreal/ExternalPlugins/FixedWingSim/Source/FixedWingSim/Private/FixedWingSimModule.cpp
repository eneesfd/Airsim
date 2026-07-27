#include "FixedWingSimLog.h"

#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogFixedWingSim);

class FFixedWingSimModule final : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        UE_LOG(LogFixedWingSim, Log, TEXT("FixedWingSim runtime module loaded"));
    }

    virtual void ShutdownModule() override
    {
    }
};

IMPLEMENT_MODULE(FFixedWingSimModule, FixedWingSim)
