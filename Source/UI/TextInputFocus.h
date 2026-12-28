#pragma once
#include <JuceHeader.h>

namespace worship
{
inline void focusTextOnOpen(juce::TextEditor& editor)
{
    editor.setWantsKeyboardFocus(true);
    editor.setExplicitFocusOrder(1);
    editor.setSelectAllWhenFocused(true);
    // Menus can restore focus to their owner as they close. Wait for that
    // dispatch to finish, without disturbing typing that has already begun.
    juce::MessageManager::callAsync([field=juce::Component::SafePointer<juce::TextEditor>(&editor)]
    {
        if(field && field->isShowing() && field->isEnabled()
           && !field->isCurrentlyBlockedByAnotherModalComponent() && !field->hasKeyboardFocus(true))
            field->grabKeyboardFocus();
    });
}

inline void focusDialogInput(juce::AlertWindow& dialog,const juce::String& name)
{
    // AlertWindow assigns order 1 to every button by default.
    for(int i=0;i<dialog.getNumButtons();++i)
        dialog.getButton(i)->setExplicitFocusOrder(0);
    if(auto* editor=dialog.getTextEditor(name))
        focusTextOnOpen(*editor);
}
}
