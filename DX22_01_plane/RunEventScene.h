#pragma once

#include "DeckGalleryPresentation.h"
#include "MenuSelection.h"
#include "Scene.h"

class RunEventScene final : public Scene
{
public:
    static std::unique_ptr<Scene> Create();
    void Update() override;
    void DrawUI() override;

private:
    MenuSelection m_Choices;
    MenuSelection m_Targets;
    MenuSelection m_Result;
    MenuSelection m_Confirmation;
    DeckGalleryPresentation::State m_DeckGallery;
    int m_ActiveChoice = -1;
    int m_ConfirmChoice = -1;
    int m_ConfirmTarget = -1;
    int m_HoveredOffer = -1;
    bool m_ResultVisible = false;
    bool m_ResultInputReady = false;
    bool m_ConfirmationInputReady = false;
    bool m_ScrollToFocus = false;
    bool m_SelectionRejected = false;
    bool m_OfferPreviewByKeyboard = false;

    void SelectChoice(int choiceIndex, int targetIndex, bool requiresConfirmation);
};
