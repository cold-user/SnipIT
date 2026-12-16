#pragma once
#include <windows.h>
#include <roapi.h>
#include <winstring.h>

namespace appearance {
// IUISettings4 from Windows.UI.ViewManagement. The SDK's MinGW header stops
// before this interface; this declares only the first method we use.
struct EffectsSettings : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_AdvancedEffectsEnabled(boolean* value)=0;
};
constexpr GUID effectsIID{0x52bb3002,0x919b,0x4d6b,{0x9b,0x78,0x8d,0xd6,0x6f,0xf4,0xb9,0x3b}};
constexpr wchar_t className[]=L"Windows.UI.ViewManagement.UISettings";

inline bool userTransparency(bool fallback) {
    DWORD value=0, size=sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER,
                        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                        L"EnableTransparency",RRF_RT_REG_DWORD,nullptr,&value,&size)==ERROR_SUCCESS
           ?value!=0:fallback;
}

inline bool advancedEffects() {
    HSTRING name=nullptr;
    HSTRING_HEADER storage{};
    IInspectable* settings=nullptr;
    if(SUCCEEDED(WindowsCreateStringReference(className,ARRAYSIZE(className)-1,&storage,&name)) &&
       SUCCEEDED(RoActivateInstance(name,&settings))) {
        EffectsSettings* effects=nullptr;
        const auto hr=settings->QueryInterface(effectsIID,reinterpret_cast<void**>(&effects));
        settings->Release();
        if(SUCCEEDED(hr)) {
            boolean enabled=0;
            const auto result=effects->get_AdvancedEffectsEnabled(&enabled);
            effects->Release();
            if(SUCCEEDED(result)) return enabled!=0;
        }
    }
    return userTransparency(true);
}
struct Preferences {
    bool contrast=false,motion=false,glass=false;
};
inline Preferences read() {
    HIGHCONTRASTW hc{};
    hc.cbSize=sizeof(hc);
    const bool contrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0) &&
                        (hc.dwFlags&HCF_HIGHCONTRASTON);
    BOOL motion=FALSE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&motion,0);
    return {contrast,!contrast && motion,!contrast && advancedEffects()};
}
} // namespace appearance
