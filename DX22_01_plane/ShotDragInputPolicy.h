#pragma once

// A drag owns its mouse input until release or an explicit interruption.
// Entering a HUD or leaving the client area does not transfer that ownership.
namespace ShotDragInputPolicy
{
    enum class Action { None, Begin, Continue, Cancel, Fire };

    struct Input
    {
        bool dragging = false;
        bool preparationAllowed = false;
        bool focused = false;
        bool insideClient = false;
        bool uiCaptured = false;
        bool popupOpen = false;
        bool leftPressed = false;
        bool leftHeld = false;
        bool leftReleased = false;
        bool rightPressed = false;
    };

    constexpr Action Evaluate(const Input& input)
    {
        if (!input.preparationAllowed || !input.focused || input.popupOpen)
            return input.dragging ? Action::Cancel : Action::None;

        if (input.dragging)
        {
            if (input.rightPressed) return Action::Cancel;
            if (input.leftReleased)
                return input.insideClient ? Action::Fire : Action::Cancel;
            // A failed input read must not leave a stale drag or invent a shot.
            return input.leftHeld ? Action::Continue : Action::Cancel;
        }

        if (input.uiCaptured) return Action::None;
        if (input.rightPressed) return Action::Cancel;
        return input.leftPressed && input.insideClient ? Action::Begin : Action::None;
    }
}
