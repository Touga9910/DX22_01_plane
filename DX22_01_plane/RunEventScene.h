#pragma once

#include "DeckGalleryPresentation.h"
#include "MenuSelection.h"
#include "Scene.h"

#include <cstdint>
#include <optional>

struct RunEventChoice;
struct RunEventViewSnapshot;

class RunEventScene final : public Scene
{
public:
    static std::unique_ptr<Scene> Create();
    void Update() override;
    void DrawUI() override;

private:
    struct RemovalTarget
    {
        int index;
        std::uint64_t instanceId;
    };

    MenuSelection m_Choices;
    MenuSelection m_Targets;
    MenuSelection m_Result;
    MenuSelection m_Confirmation;
    DeckGalleryPresentation::State m_DeckGallery;
    std::optional<RemovalTarget> m_ConfirmedRemoval;
    std::optional<RemovalTarget> m_ToggledMaterial;
    bool m_MaterialConfirmRequested = false;
    bool m_MaterialCancelRequested = false;
    int m_RemovalChoice = -1;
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
    void DrawRemovalGallery(const RunEventViewSnapshot& view, const RunEventChoice& choice);
    void OpenMaterialGallery();
    void DrawMaterialGallery(const RunEventViewSnapshot& view, const RunEventChoice& choice);
};
