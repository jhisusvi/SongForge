#include "NativeOwner.h"
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace pillo
{
    static juce::Component::SafePointer<juce::Component> gOwner;

    void setOwnerWindow (juce::Component* c) { gOwner = c; }

    void attachToOwner (juce::Component& w)
    {
#if JUCE_WINDOWS
        if (gOwner == nullptr) return;
        auto* mp = gOwner->getPeer();
        auto* wp = w.getPeer();
        if (mp == nullptr || wp == nullptr) return;
        SetWindowLongPtr ((HWND) wp->getNativeHandle(), GWLP_HWNDPARENT, (LONG_PTR) (HWND) mp->getNativeHandle());
#else
        juce::ignoreUnused (w);
#endif
    }
}
