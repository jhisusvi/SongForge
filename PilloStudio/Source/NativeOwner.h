#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Las ventanas auxiliares (plugins, piano roll, voces) pertenecen a la ventana principal de Pillo:
// quedan siempre encima de ella, se esconden con ella y no tapan otros programas.
namespace pillo
{
    void setOwnerWindow (juce::Component* mainWindow);
    void attachToOwner (juce::Component& window);      // llamar con la ventana ya visible
}
