#pragma once
#include <JuceHeader.h>

namespace worship
{
// The single-line block filter owns text commands. The picker owns row
// navigation, acceptance and dismissal, each handled exactly once.
class BlockSearchEditor final : public juce::TextEditor
{
public:
    bool keyPressed(const juce::KeyPress& key) override
    {
        const auto mods = key.getModifiers();
        if (mods.isCommandDown() && !mods.isAltDown())
        {
            switch (key.getKeyCode())
            {
                case 'A': case 'a': selectAll(); return true;
                case 'C': case 'c': copyToClipboard(); return true;
                case 'X': case 'x': cutToClipboard(); return true;
                case 'V': case 'v': pasteFromClipboard(); return true;
                default: break;
            }
        }
        if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey
            || key == juce::KeyPress::returnKey || key == juce::KeyPress::escapeKey)
            return false;
        return juce::TextEditor::keyPressed(key);
    }
};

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
