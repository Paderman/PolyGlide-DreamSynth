#pragma once
#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/vstgui.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace PolyGlide {

class VectorToggle;

class PolyGlideEditor : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener 
{
public:
    explicit PolyGlideEditor(void* controller);
    bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType = VSTGUI::PlatformType::kDefaultNative) SMTG_OVERRIDE;
    void PLUGIN_API close() SMTG_OVERRIDE;
    void valueChanged(VSTGUI::CControl* pControl) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value);

    void saveUserPreset();
    void loadUserPreset();
    void loadPresetFile(const std::string& path);
    void showPresetMenu();
    void stepPreset(int direction);
    VSTGUI::CMessageResult notify(VSTGUI::CBaseObject* sender, const char* message) SMTG_OVERRIDE;

private:
    void addSectionBox(VSTGUI::CFrame* frame, VSTGUI::CCoord x, VSTGUI::CCoord y, VSTGUI::CCoord w, VSTGUI::CCoord h, const char* title);
    void addPowerToggle(VSTGUI::CFrame* frame, VSTGUI::CCoord x, VSTGUI::CCoord y, Steinberg::Vst::ParamID tag, const char* label);
    void addRotaryKnob(VSTGUI::CFrame* frame, VSTGUI::CCoord x, VSTGUI::CCoord y, Steinberg::Vst::ParamID tag, const char* label);
    void addVerticalSlider(VSTGUI::CFrame* frame, VSTGUI::CCoord x, VSTGUI::CCoord y, VSTGUI::CCoord h, Steinberg::Vst::ParamID tag, const char* label);
    void addDropdownSlot(VSTGUI::CFrame* frame, VSTGUI::CCoord x, VSTGUI::CCoord y, VSTGUI::CCoord w, Steinberg::Vst::ParamID tag, const char* label);
    std::string valueText(Steinberg::Vst::ParamID tag, float norm);
    void syncValueBox(Steinberg::Vst::ParamID tag, float norm);
    void setReadmeVisible(bool show);
    void recognisePreset();
    void changeParameter(Steinberg::Vst::ParamID tag, float value);
    void resetControl(Steinberg::Vst::ParamID tag, bool showMenu);
    void loadWave(int oscIdx, const std::string &path);
    void savePresetFile(std::string finalPath);
    void openFileDialog(VSTGUI::CNewFileSelector *selector, std::function<void(const std::string &)> chosen);
    void updatePresetName();

    std::vector<VSTGUI::CControl*> controls;
    std::map<Steinberg::Vst::ParamID, VSTGUI::CTextEdit*> valueBoxes;
    VectorToggle* loadPresetBtn = nullptr;
    VectorToggle* loadWaveBtn[2] = {};
    std::string shownPreset;
    VSTGUI::SharedPointer<VSTGUI::CNewFileSelector> fileDialog;      // the one that is open
    std::shared_ptr<int> alive = std::make_shared<int>(0);
    VectorToggle* readmeBtn = nullptr;
    VectorToggle* readmeCloseBtn = nullptr;
    VSTGUI::CViewContainer* readmeOverlay = nullptr;
};

} // namespace PolyGlide
