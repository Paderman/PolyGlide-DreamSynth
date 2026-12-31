#include "PluginEditor.h"
#include "PluginController.h"
#include "pluginterfaces/base/ustring.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <filesystem>
#if SMTG_OS_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#else
#include <dlfcn.h>
#endif
#if SMTG_OS_LINUX
#include "public.sdk/source/vst/vstgui_linux_runloop_support.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platform_x11.h"
#endif

namespace PolyGlide
{

    using namespace VSTGUI;

    enum ActionTags : int32_t
{
    kSavePresetTag = 9000,
    kLoadPresetTag = 9001,
    kLoadWave1Tag = 9002,
    kLoadWave2Tag = 9003,
    kReadmeTag = 9004,
    kReadmeCloseTag = 9005,
    kPreviousPresetTag = 9006,
    kNextPresetTag = 9007,
    kTextEditBase = 10000
};

    static void strokeArc(CDrawContext *context, const CRect &rect, float start, float end)
    {
#if SMTG_OS_LINUX      // drawArc takes degrees for radians there (VST3 SDK 3.8.1), a path does not
        if (end - start < 0.01f)
            return;
        if (auto path = owned(context->createGraphicsPath()))
        {
            path->addArc(rect, start, end, true);
            context->drawGraphicsPath(path, CDrawContext::kPathStroked);
        }
#else
        context->drawArc(rect, start, end);
#endif
    }

    // VSTGUI passes paths as UTF-8, on every system
    static std::filesystem::path fromUtf8(const std::string &path) { return std::filesystem::u8path(path); }

    // The presets that come with the plugin lie inside its bundle: <name>.vst3/Contents/Resources/Presets
    static std::filesystem::path suppliedPresetFolder()
    {
        static const int here = 0;
        std::filesystem::path binary;
#if SMTG_OS_WINDOWS
        HMODULE module = nullptr;
        std::wstring name(32768, L'\0');
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&here), &module))
        {
            name.resize(GetModuleFileNameW(module, &name[0], static_cast<DWORD>(name.size())));
            binary = name;
        }
#else
        Dl_info info = {};
        if (dladdr(&here, &info) && info.dli_fname)
            binary = info.dli_fname;
#endif
        return binary.parent_path().parent_path() / "Resources" / "Presets";
    }

    // Presets the user saves. They survive an update of the plugin.
    static std::filesystem::path userPresetFolder()
    {
#if SMTG_OS_WINDOWS
        wchar_t documents[MAX_PATH] = {};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, documents)))
            return {};
        return std::filesystem::path(documents) / "PolyGlide-DreamSynth" / "Presets";
#else
        const char *home = std::getenv("HOME");
        return home ? std::filesystem::path(home) / ".local/share/PolyGlide-DreamSynth/Presets" : std::filesystem::path();
#endif
    }

    static std::string lastWaveDir;

    static void beginInPresetFolder(CNewFileSelector *selector)
    {
        std::error_code error;
        const auto folder = userPresetFolder();
        std::filesystem::create_directories(folder, error);
        if (std::filesystem::is_directory(folder, error))
            selector->setInitialDirectory(folder.u8string().c_str());
    }

    // The presets that come with the synth begin with a number: "05_Vangelis_Horizon"
    static bool isSuppliedPreset(const std::string &name)
    {
        return name.size() > 3 && std::isdigit((unsigned char)name[0]) && std::isdigit((unsigned char)name[1]) && name[2] == '_';
    }

    static std::string readablePresetName(std::string name)
    {
        if (isSuppliedPreset(name))
            name.erase(0, 3);
        std::replace(name.begin(), name.end(), '_', ' ');
        return name;
    }

    // Windows takes a single & in a menu as the mark of a shortcut
    static std::string menuText(std::string text)
    {
#ifdef _WIN32
        for (size_t at = 0; (at = text.find('&', at)) != std::string::npos; at += 2)
            text.insert(at, 1, '&');
#endif
        return text;
    }

    static const char *const presetGroups[] = {"Pads", "Strings", "Choirs", "Brass & Winds", "Keys & Bells", "Leads", "Bass", "My presets"};

    static int presetGroup(const std::string &name)
    {
        if (!isSuppliedPreset(name))
            return 7;
        static const struct { const char *word; int group; } words[] = {
            {"Choir", 2}, {"String", 1}, {"Violins", 1}, {"Cello", 1}, {"Orchestra", 1}, {"Sitar", 1}, {"Harp_", 1},
            {"Brass", 3}, {"Flute", 3}, {"Oboe", 3}, {"Bass", 6}, {"303", 6}, {"Lead", 5}, {"Grit", 5}, {"SciFi", 5}, {"Sine", 5}, {"Fifths", 5},
            {"Rhodes", 4}, {"Keys", 4}, {"Clavinet", 4}, {"Harpsichord", 4}, {"Organ", 4}, {"Marimba", 4}, {"Kalimba", 4}, {"Bell", 4}, {"Music_Box", 4}, {"Vibraphone", 4}};
        for (auto &w : words)
            if (name.find(w.word) != std::string::npos)
                return w.group;
        return 0;
    }

    // In the order of the menu
    static std::vector<std::filesystem::path> presetFiles()
    {
        std::vector<std::filesystem::path> files;
        for (const auto &folder : {userPresetFolder(), suppliedPresetFolder()})
        {
            std::error_code error;
            for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
            {
                const auto &file = it->path();
                const bool known = std::any_of(files.begin(), files.end(), [&](const auto &f) { return f.filename() == file.filename(); });
                if (file.extension() == ".pgpreset" && !known)      // a user preset replaces a supplied one of the same name
                    files.push_back(file);
            }
        }
        std::sort(files.begin(), files.end(), [](const auto &a, const auto &b) {
            const int first = presetGroup(a.stem().u8string()), second = presetGroup(b.stem().u8string());
            return first != second ? first < second : a < b;
        });
        return files;
    }

    // Double click or middle button: default value. Right button: menu.
    struct Resettable
    {
        std::function<void(bool menu)> onReset;

        bool wantsReset(const CButtonState &buttons) const
        {
            const bool menu = buttons.isRightButton();
            if (!onReset || !(menu || (buttons.getButtonState() & kMButton) || (buttons.isLeftButton() && buttons.isDoubleClick())))
                return false;
            onReset(menu);
            return true;
        }
    };

    class VectorKnob : public CControl, public Resettable
    {
    public:
        VectorKnob(const CRect &size, IControlListener *listener, int32_t tag)
            : CControl(size, listener, tag) {}

        void draw(CDrawContext *context) override
        {
            context->setDrawMode(kAntiAliasing);
            CRect r = getViewSize();
            CPoint center = r.getCenter();
            CCoord radius = 17.0;

            context->setFrameColor(CColor(35, 53, 84, 255));
            context->setLineWidth(3.0);
            strokeArc(context, CRect(center.x - radius, center.y - radius, center.x + radius, center.y + radius), 135.f, 405.f);

            float norm = getValueNormalized();
            float endAngle = 135.f + norm * 270.f;
            context->setFrameColor(CColor(0, 229, 255, 255));
            strokeArc(context, CRect(center.x - radius, center.y - radius, center.x + radius, center.y + radius), 135.f, endAngle);

            CCoord capR = radius * 0.72;
            context->setFillColor(CColor(16, 26, 48, 255));
            context->setFrameColor(CColor(58, 80, 107, 255));
            context->setLineWidth(1.5);
            context->drawEllipse(CRect(center.x - capR, center.y - capR, center.x + capR, center.y + capR), kDrawFilledAndStroked);

            double rad = (135.0 + norm * 270.0) * 3.14159265 / 180.0;
            CPoint p1(center.x + std::cos(rad) * (capR * 0.25), center.y + std::sin(rad) * (capR * 0.25));
            CPoint p2(center.x + std::cos(rad) * (capR * 0.88), center.y + std::sin(rad) * (capR * 0.88));
            context->setFrameColor(CColor(255, 255, 255, 255));
            context->setLineWidth(2.0);
            context->drawLine(p1, p2);

            setDirty(false);
        }

        CMouseEventResult onMouseDown(CPoint &where, const CButtonState &buttons) override
        {
            if (!isEditing() && wantsReset(buttons))
                return kMouseDownEventHandledButDontNeedMovedOrUpEvents;
            if (buttons.isLeftButton())
            {
                lastY = where.y;
                beginEdit();
                return kMouseEventHandled;
            }
            return kMouseEventNotHandled;
        }

        CMouseEventResult onMouseMoved(CPoint &where, const CButtonState &buttons) override
        {
            if (isEditing())
            {
                float speed = buttons.isShiftSet() ? 0.001f : 0.005f;
                float delta = static_cast<float>(lastY - where.y) * speed;
                lastY = where.y;
                setValueNormalized(std::max(0.0f, std::min(1.0f, getValueNormalized() + delta)));
                valueChanged();
                invalid();
                return kMouseEventHandled;
            }
            return kMouseEventNotHandled;
        }

        CMouseEventResult onMouseUp(CPoint &where, const CButtonState &buttons) override
        {
            if (isEditing())
            {
                endEdit();
                return kMouseEventHandled;
            }
            return kMouseEventNotHandled;
        }

        CLASS_METHODS(VectorKnob, CControl)
    private:
        CCoord lastY = 0;
    };

    class VectorSlider : public CControl, public Resettable
    {
    public:
        VectorSlider(const CRect &size, IControlListener *listener, int32_t tag)
            : CControl(size, listener, tag) {}

        void draw(CDrawContext *context) override
        {
            context->setDrawMode(kAntiAliasing);
            CRect r = getViewSize();
            CRect trackRect(r.left + 14, r.top + 2, r.right - 14, r.bottom - 2);

            context->setFillColor(CColor(11, 19, 43, 255));
            context->setFrameColor(CColor(58, 80, 107, 255));
            context->setLineWidth(1.2);
            context->drawRect(trackRect, kDrawFilledAndStroked);

            float norm = getValueNormalized();
            CCoord fillTop = trackRect.bottom - norm * trackRect.getHeight();
            CRect fillRect(trackRect.left + 2, fillTop, trackRect.right - 2, trackRect.bottom - 1);
            context->setFillColor(CColor(0, 180, 216, 220));
            context->drawRect(fillRect, kDrawFilled);

            CRect thumbRect(trackRect.left - 5, fillTop - 4, trackRect.right + 5, fillTop + 4);
            context->setFillColor(CColor(224, 251, 252, 255));
            context->setFrameColor(CColor(0, 229, 255, 255));
            context->drawRect(thumbRect, kDrawFilledAndStroked);

            setDirty(false);
        }

        CMouseEventResult onMouseDown(CPoint &where, const CButtonState &buttons) override
        {
            if (!isEditing() && wantsReset(buttons))
                return kMouseDownEventHandledButDontNeedMovedOrUpEvents;
            if (buttons.isLeftButton())
            {
                beginEdit();
                updateFromY(where.y);
                return kMouseEventHandled;
            }
            return kMouseEventNotHandled;
        }

        CMouseEventResult onMouseMoved(CPoint &where, const CButtonState &buttons) override
        {
            if (isEditing())
            {
                updateFromY(where.y);
                return kMouseEventHandled;
            }
            return kMouseEventNotHandled;
        }
        CMouseEventResult onMouseUp(CPoint &where, const CButtonState &buttons) override
        {
            if (isEditing())
            {
                endEdit();
                return kMouseEventHandled;
            }
            return kMouseEventNotHandled;
        }

        CLASS_METHODS(VectorSlider, CControl)
    private:
        void updateFromY(CCoord y)
        {
            CRect r = getViewSize();
            CCoord top = r.top + 2;
            CCoord bottom = r.bottom - 2;
            float norm = 1.0f - static_cast<float>((y - top) / (bottom - top));
            setValueNormalized(std::max(0.0f, std::min(1.0f, norm)));
            valueChanged();
            invalid();
        }
    };

class VectorToggle : public CControl {
public:
    VectorToggle(const CRect& size, IControlListener* listener, int32_t tag, const char* txt, bool momentary = false)
        : CControl(size, listener, tag), label(txt), isMomentary(momentary) {}

    void setLabel(const std::string& newLabel, bool highlight = false) {
        label = newLabel;
        isHighlighted = highlight;
        invalid();
    }

    void draw(CDrawContext* context) override {
        context->setDrawMode(kAntiAliasing);
        CRect r = getViewSize();
        bool on = getValueNormalized() >= 0.5f;

        if (isHighlighted) {
            context->setFillColor(CColor(255, 165, 0, 255));
            context->setFrameColor(CColor(255, 210, 128, 255));
            context->setLineWidth(1.2);
            context->drawRect(r, kDrawFilledAndStroked);

            context->setFont(kNormalFontSmaller);
            context->setFontColor(CColor(0, 0, 0, 255));
            context->drawString(label.c_str(), r, kCenterText);
        } else {
            context->setFillColor(on ? CColor(0, 180, 216, 255) : CColor(20, 33, 61, 255));
            context->setFrameColor(on ? CColor(144, 224, 239, 255) : CColor(58, 80, 107, 255));
            context->setLineWidth(1.2);
            context->drawRect(r, kDrawFilledAndStroked);

            context->setFont(kNormalFontSmaller);
            context->setFontColor(on ? CColor(11, 19, 43, 255) : CColor(180, 197, 228, 255));
            context->drawString(label.c_str(), r, kCenterText);
        }
        setDirty(false);
    }

    CMouseEventResult onMouseDown(CPoint& where, const CButtonState& buttons) override {
        if (buttons.isLeftButton()) {
            beginEdit();
            if (isMomentary) {
                setValueNormalized(1.0f);
                valueChanged();
                setValueNormalized(0.0f);
            } else {
                setValueNormalized(getValueNormalized() >= 0.5f ? 0.0f : 1.0f);
                valueChanged();
            }
            endEdit();
            invalid();
            return kMouseEventHandled;
        }
        return kMouseEventNotHandled;
    }

    CLASS_METHODS(VectorToggle, CControl)
private:
    std::string label;
    bool isMomentary = false;
    bool isHighlighted = false;
};

    PolyGlideEditor::PolyGlideEditor(void *controller)
        : VSTGUIEditor(controller)
    {
        Steinberg::ViewRect viewRect(0, 0, 920, 580);
        setRect(viewRect);
    }

    bool PLUGIN_API PolyGlideEditor::open(void *parent, const PlatformType &platformType)
    {
#if SMTG_OS_LINUX      // the window needs the event loop of the host, otherwise it crashes
        const auto *linuxFactory = getPlatformFactory().asLinuxFactory();
        if (!linuxFactory->getRunLoop())
            Steinberg::Linux::setupVSTGUIRunloop(plugFrame);
        if (!linuxFactory->getRunLoop())
            return false;
        X11::FrameConfig linuxConfig;
        linuxConfig.runLoop = linuxFactory->getRunLoop();
        IPlatformFrameConfig *frameConfig = &linuxConfig;
#else
        IPlatformFrameConfig *frameConfig = nullptr;
#endif
        CRect frameSize(0, 0, 920, 580);
        auto *newFrame = new CFrame(frameSize, this);
        newFrame->setBackgroundColor(CColor(11, 19, 43, 255));

        auto *pgCtrl = dynamic_cast<PluginController *>(controller.get());

        CRect headerRect(12, 8, 566, 42);
        auto *headerLabel = new CTextLabel(headerRect, "POLYGLIDE - DREAMSYNTH   |   POLYPHONIC CHORD GLIDE & 3-FILTER ENGINE");
        headerLabel->setBackColor(CColor(20, 33, 61, 255));
        headerLabel->setFrameColor(CColor(0, 229, 255, 180));
        headerLabel->setFontColor(CColor(0, 229, 255, 255));
        headerLabel->setFont(kNormalFontBig);
        newFrame->addView(headerLabel);
        readmeBtn = new VectorToggle(CRect(571, 11, 625, 39), this, kReadmeTag, "README", true);
        newFrame->addView(readmeBtn);
        auto *saveBtn = new VectorToggle(CRect(630, 11, 710, 39), this, kSavePresetTag, "SAVE PRESET", true);
        newFrame->addView(new VectorToggle(CRect(865, 11, 885, 39), this, kPreviousPresetTag, "<", true));
        newFrame->addView(new VectorToggle(CRect(888, 11, 908, 39), this, kNextPresetTag, ">", true));
        loadPresetBtn = new VectorToggle(CRect(718, 11, 862, 39), this, kLoadPresetTag, "PRESETS", true);
        newFrame->addView(saveBtn);
        newFrame->addView(loadPresetBtn);
        shownPreset.clear();


        // ROW 1: OSC 1 | OSC 2 | AUX (RING & NOISE) | PITCH ENV & LFO
        addSectionBox(newFrame, 12, 52, 235, 165, "OSCILLATOR 1");
        auto *loadW1 = new VectorToggle(CRect(124, 57, 180, 75), this, kLoadWave1Tag, "LOAD FILE", true);
        loadWaveBtn[0] = loadW1;
        newFrame->addView(loadW1);
        addPowerToggle(newFrame, 185, 57, kOsc1OnId, "ON");
        addDropdownSlot(newFrame, 20, 82, 218, kOsc1WaveId, "WAVEFORM");
        if (pgCtrl && pgCtrl->hasCustomWave[0])
        {
            if (auto *menu = dynamic_cast<COptionMenu *>(controls.back()))
            {
                if (auto *entry = menu->getEntry(11))
                {
                    entry->setTitle(pgCtrl->customWaveName[0].c_str());
                }
            }
        }
        addRotaryKnob(newFrame, 30, 124, kOsc1VolId, "VOL");
        addRotaryKnob(newFrame, 105, 124, kOsc1TuneId, "FINE");
        addRotaryKnob(newFrame, 180, 124, kOsc1AipsId, "AIPS");

        addSectionBox(newFrame, 257, 52, 235, 165, "OSCILLATOR 2");
        auto *loadW2 = new VectorToggle(CRect(369, 57, 425, 75), this, kLoadWave2Tag, "LOAD FILE", true);
        loadWaveBtn[1] = loadW2;
        newFrame->addView(loadW2);
        addPowerToggle(newFrame, 430, 57, kOsc2OnId, "ON");
        addDropdownSlot(newFrame, 265, 82, 218, kOsc2WaveId, "WAVEFORM");
        if (pgCtrl && pgCtrl->hasCustomWave[1])
        {
            if (auto *menu = dynamic_cast<COptionMenu *>(controls.back()))
            {
                if (auto *entry = menu->getEntry(11))
                {
                    entry->setTitle(pgCtrl->customWaveName[1].c_str());
                }
            }
        }

        addRotaryKnob(newFrame, 275, 124, kOsc2VolId, "VOL");
        addRotaryKnob(newFrame, 350, 124, kOsc2TuneId, "FINE");
        addRotaryKnob(newFrame, 425, 124, kOsc2AipsId, "AIPS");

        addSectionBox(newFrame, 502, 52, 165, 165, "RING & NOISE");
        addPowerToggle(newFrame, 514, 82, kRingOnId, "RING");
        addRotaryKnob(newFrame, 520, 114, kRingVolId, "LEVEL");
        addPowerToggle(newFrame, 594, 82, kNoiseOnId, "NOISE");
        addRotaryKnob(newFrame, 600, 114, kNoiseVolId, "LEVEL");

        addSectionBox(newFrame, 677, 52, 231, 165, "PITCH ENV & LFO");
        addRotaryKnob(newFrame, 686, 100, kPitchEnvAmtId, "ENV AMT");
        addRotaryKnob(newFrame, 741, 100, kPitchEnvDecId, "DECAY");
        addRotaryKnob(newFrame, 796, 100, kPitchLfoRateId, "LFO HZ");
        addRotaryKnob(newFrame, 851, 100, kPitchLfoAmtId, "LFO AMT");
        // ROW 2: FILTER 1 | FILTER 2 | FILTER 3 | FILTER ADSR & LFO
        addSectionBox(newFrame, 12, 227, 215, 170, "FILTER 1");
        addPowerToggle(newFrame, 165, 232, kF1OnId, "ON");
        addDropdownSlot(newFrame, 20, 256, 198, kF1TypeId, "MODE");
        addRotaryKnob(newFrame, 28, 300, kF1CutoffId, "FREQ");
        addRotaryKnob(newFrame, 96, 300, kF1ResoId, "RESO");
        addRotaryKnob(newFrame, 164, 300, kF1EnvAmtId, "ENV");

        addSectionBox(newFrame, 237, 227, 225, 170, "FILTER 2");
        addPowerToggle(newFrame, 355, 232, kF2RouteF1Id, "SER F1");
        addPowerToggle(newFrame, 405, 232, kF2OnId, "ON");
        addDropdownSlot(newFrame, 245, 256, 208, kF2TypeId, "MODE");
        addRotaryKnob(newFrame, 275, 300, kF2CutoffId, "FREQ");
        addRotaryKnob(newFrame, 375, 300, kF2ResoId, "RESO");

        addSectionBox(newFrame, 472, 227, 225, 170, "FILTER 3");
        addPowerToggle(newFrame, 590, 232, kF3RouteF2Id, "SER F2");
        addPowerToggle(newFrame, 640, 232, kF3OnId, "ON");
        addDropdownSlot(newFrame, 480, 256, 208, kF3TypeId, "MODE");
        addRotaryKnob(newFrame, 510, 300, kF3CutoffId, "FREQ");
        addRotaryKnob(newFrame, 610, 300, kF3ResoId, "RESO");

        addSectionBox(newFrame, 707, 227, 201, 170, "FILTER ENV & LFO");
        addRotaryKnob(newFrame, 714, 248, kFiltAttackId, "ATK");
        addRotaryKnob(newFrame, 761, 248, kFiltDecayId, "DEC");
        addRotaryKnob(newFrame, 808, 248, kFiltSustainId, "SUS");
        addRotaryKnob(newFrame, 855, 248, kFiltReleaseId, "REL");
        addRotaryKnob(newFrame, 745, 322, kFiltLfoRateId, "LFO HZ");
        addRotaryKnob(newFrame, 822, 322, kFiltLfoAmtId, "LFO AMT");

        // ROW 3: POLY GLIDE & MASTER | AMP ENVELOPE | DISTORTION & DELAY
        addSectionBox(newFrame, 12, 407, 290, 162, "POLYPHONIC CHORD GLIDE & MASTER");
        addPowerToggle(newFrame, 225, 412, kGlideModeId, "GLIDE ON");
        addRotaryKnob(newFrame, 40, 452, kMasterGlideId, "GLIDE MS");
        addRotaryKnob(newFrame, 130, 452, kMasterVolId, "MASTER");
        addRotaryKnob(newFrame, 220, 452, kFxDelayId, "DELAY");

        addSectionBox(newFrame, 312, 407, 340, 162, "AMP ENVELOPE (ADSR)");
        addVerticalSlider(newFrame, 355, 430, 88, kAmpAttackId, "ATTACK");
        addVerticalSlider(newFrame, 430, 430, 88, kAmpDecayId, "DECAY");
        addVerticalSlider(newFrame, 505, 430, 88, kAmpSustainId, "SUSTAIN");
        addVerticalSlider(newFrame, 580, 430, 88, kAmpReleaseId, "RELEASE");

        addSectionBox(newFrame, 662, 407, 246, 162, "DISTORTION DRIVE");
        addPowerToggle(newFrame, 845, 412, kDistOnId, "ON");
        addRotaryKnob(newFrame, 755, 452, kDistDriveId, "DRIVE");

        // README POP-OUT OVERLAY
        readmeOverlay = new CViewContainer(frameSize);
        readmeOverlay->setBackgroundColor(CColor(5, 9, 20, 215));

        CRect modalRect(70, 48, 850, 532); // 780 x 484 centered
        auto *modalCard = new CViewContainer(modalRect);
        modalCard->setBackgroundColor(CColor(15, 25, 50, 255));

        auto *modalBorder = new CTextLabel(CRect(0, 0, 780, 484), "");
        modalBorder->setBackColor(CColor(15, 25, 50, 255));
        modalBorder->setFrameColor(CColor(0, 229, 255, 200));
        modalBorder->setMouseEnabled(false);
        modalCard->addView(modalBorder);

        auto *modalTitle = new CTextLabel(CRect(16, 12, 670, 40), "POLYGLIDE-DREAMSYNTH   |   README & OVERVIEW");
        modalTitle->setBackColor(CColor(0, 0, 0, 0));
        modalTitle->setFrameColor(CColor(0, 0, 0, 0));
        modalTitle->setFontColor(CColor(0, 229, 255, 255));
        modalTitle->setFont(kNormalFontBig);
        modalTitle->setHoriAlign(kLeftText);
        modalTitle->setMouseEnabled(false);
        modalCard->addView(modalTitle);

        readmeCloseBtn = new VectorToggle(CRect(684, 14, 764, 42), this, kReadmeCloseTag, "CLOSE", true);
        modalCard->addView(readmeCloseBtn);

        const char *leftColText =
            "MAIN IDEA & PURPOSE\n"
            "Traditional portamento is almost always locked to monophonic leads, forcing chords to jump abruptly from one voicing to the next. PolyGlide-DreamSynth brings fluid, liquid pitch-gliding to full polyphony—allowing individual voices in a chord or drone arrangement to drift and resolve organically into new harmonies.\n\n"
            "Designed specifically with ambient production, slow-moving chord progressions, and MuLab 10 workflows in mind, it strips away menu-diving clutter in favor of immediate sonic sculpting.\n\n"
            "KEY FEATURES\n"
            "• 8-Voice Polyphonic Glide Engine: Per-voice portamento (Glide MS) with smooth trajectory control for natural string and vocal-like phrasing.\n\n"
            "• Dual Oscillators: OSC 1 & OSC 2 with your own waveforms and recordings (WAV, AIFF, FLAC, OGG, MP3), fine detune, volume, and AIPS shaping."; 

        const char *rightColText =
            "• Ring & Noise Aux: Built-in ring modulation and noise generator for gritty harmonics and atmospheric air.\n\n"
            "• 3-Filter Routing Engine: Three multimode resonant filters (Filter 1, 2, 3) with optional serial routing (SER F1 / SER F2) plus dedicated Filter ADSR & LFO.\n\n"
            "• Pitch & Amp Modulation: Pitch Envelope & LFO paired with a long-tail Amplitude ADSR for slow ambient swells.\n\n"
            "• Master, Delay & Drive: Polyphonic chord glide toggle, stereo master output, delay, and distortion drive.\n\n"
            "• DAW Integration: Native 64-bit VST3 built for MuLab 10 with full host automation and Save/Load Preset support.\n\n"
            "• Preset Format (.pgpreset): Compact binary patch file storing raw 32-bit float parameter states for instant recall via SAVE PRESET and the preset menu (binary format—do not edit in a text editor).";

        auto *leftBody = new CMultiLineTextLabel(CRect(16, 52, 384, 468));
        leftBody->setLineLayout(CMultiLineTextLabel::LineLayout::wrap);
        leftBody->setBackColor(CColor(9, 14, 28, 255));
        leftBody->setFrameColor(CColor(0, 229, 255, 90));
        leftBody->setFontColor(CColor(220, 232, 245, 255));
        leftBody->setFont(kNormalFont);
        leftBody->setHoriAlign(kLeftText);
        leftBody->setTextInset(CPoint(12, 12));
        leftBody->setText(leftColText);
        leftBody->setMouseEnabled(false);
        modalCard->addView(leftBody);

        auto *rightBody = new CMultiLineTextLabel(CRect(396, 52, 764, 468));
        rightBody->setLineLayout(CMultiLineTextLabel::LineLayout::wrap);
        rightBody->setBackColor(CColor(9, 14, 28, 255));
        rightBody->setFrameColor(CColor(0, 229, 255, 90));
        rightBody->setFontColor(CColor(220, 232, 245, 255));
        rightBody->setFont(kNormalFont);
        rightBody->setHoriAlign(kLeftText);
        rightBody->setTextInset(CPoint(12, 12));
        rightBody->setText(rightColText);
        rightBody->setMouseEnabled(false);
        modalCard->addView(rightBody);

        readmeOverlay->addView(modalCard);
        readmeOverlay->setVisible(false);
        newFrame->addView(readmeOverlay);

        newFrame->open(parent, platformType, frameConfig);
        frame = newFrame;

        for (auto *ctrl : controls)
        {
            auto tag = static_cast<Steinberg::Vst::ParamID>(ctrl->getTag());
            float norm = static_cast<float>(controller->getParamNormalized(tag));
            ctrl->setValueNormalized(norm);
            syncValueBox(tag, norm);
        }
        updatePresetName();
        return true;
    }

    void PLUGIN_API PolyGlideEditor::close()
    {
        if (auto dialog = fileDialog)
        {
            fileDialog = nullptr;
            dialog->cancel();
        }
        controls.clear();
        valueBoxes.clear();
        loadPresetBtn = nullptr;
        loadWaveBtn[0] = loadWaveBtn[1] = nullptr;
        readmeBtn = nullptr;
        readmeCloseBtn = nullptr;
        readmeOverlay = nullptr;
        if (frame)
        {
            frame->forget();
            frame = nullptr;
        }
    }

    void PolyGlideEditor::setReadmeVisible(bool show)
{
    if (readmeOverlay)
    {
        readmeOverlay->setVisible(show);
        readmeOverlay->invalid();
    }
    if (frame)
        frame->invalid();
}
    void PolyGlideEditor::valueChanged(CControl *pControl)
    {
        int32_t tag = pControl->getTag();
        if (tag == kReadmeTag)
        {
            if (readmeBtn) readmeBtn->setValue(0.0f);
            setReadmeVisible(readmeOverlay ? !readmeOverlay->isVisible() : true);
            return;
        }
        if (tag == kReadmeCloseTag)
        {
            if (readmeCloseBtn) readmeCloseBtn->setValue(0.0f);
            setReadmeVisible(false);
            return;
        }
        if (tag == kSavePresetTag)
        {
            saveUserPreset();
            return;
        }
        if (tag == kLoadPresetTag)
        {
            if (!frame->doAfterEventProcessing([this] { showPresetMenu(); }))
                showPresetMenu();
            return;
        }
        if (tag == kPreviousPresetTag || tag == kNextPresetTag)
        {
            stepPreset(tag == kNextPresetTag ? 1 : -1);
            return;
        }
        if (tag == kLoadWave1Tag || tag == kLoadWave2Tag)
        {
            int oscIdx = (tag == kLoadWave1Tag) ? 0 : 1;
            auto selector = owned(CNewFileSelector::create(frame, CNewFileSelector::kSelectFile));
            if (selector)
            {
                selector->setTitle(oscIdx == 0 ? "Select Osc 1 Waveform or Recording" : "Select Osc 2 Waveform or Recording");
                if (!lastWaveDir.empty() && std::filesystem::exists(fromUtf8(lastWaveDir)))
                {
                    selector->setInitialDirectory(lastWaveDir.c_str());
                }
                else if (const char *userProfile = std::getenv("USERPROFILE"))
                {
                    auto musicDir = std::filesystem::path(userProfile) / "Music";
                    if (std::filesystem::exists(musicDir))
                        selector->setInitialDirectory(musicDir.u8string().c_str());
                }
                static const char *const types[][2] = {{"WAV", "wav"}, {"FLAC", "flac"}, {"AIFF", "aif"}, {"AIFF", "aiff"}, {"OGG Vorbis", "ogg"}, {"MP3", "mp3"}};
                for (auto &type : types)
                    selector->addFileExtension(CFileExtension(type[0], type[1]));
                openFileDialog(selector, [this, oscIdx](const std::string &path) { loadWave(oscIdx, path); });
            }
            return;
        }

        if (tag >= kTextEditBase)
        {
            auto paramTag = static_cast<Steinberg::Vst::ParamID>(tag - kTextEditBase);
            if (auto *txtEdit = dynamic_cast<CTextEdit *>(pControl))
            {
                std::string str = txtEdit->getText().getString();
                char *endPtr = nullptr;
                double plainVal = std::strtod(str.c_str(), &endPtr);
                if (endPtr != str.c_str())
                {
                    float norm = 0.0f;
                    if (auto *param = controller->getParameterObject(paramTag))
                    {
                        norm = static_cast<float>(param->toNormalized(plainVal));
                    }
                    norm = std::max(0.0f, std::min(1.0f, norm));
                    controller->beginEdit(paramTag);
                    controller->setParamNormalized(paramTag, norm);
                    controller->performEdit(paramTag, norm);
                    controller->endEdit(paramTag);
                    setParamNormalized(paramTag, norm);
                }
                else
                {
                    syncValueBox(paramTag, static_cast<float>(controller->getParamNormalized(paramTag)));
                }
            }
            return;
        }

        auto paramTag = static_cast<Steinberg::Vst::ParamID>(tag);
        float norm = pControl->getValueNormalized();
        controller->setParamNormalized(paramTag, norm);
        controller->performEdit(paramTag, norm);
        syncValueBox(paramTag, norm);
    }

    Steinberg::tresult PLUGIN_API PolyGlideEditor::setParamNormalized(Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value)
    {
        float norm = static_cast<float>(value);
        for (auto *ctrl : controls)
        {
            if (static_cast<Steinberg::Vst::ParamID>(ctrl->getTag()) == tag)
            {
                ctrl->setValueNormalized(norm);
                ctrl->invalid();
            }
        }
        syncValueBox(tag, norm);
        return Steinberg::kResultOk;
    }

    // The value as shown, with its unit
    std::string PolyGlideEditor::valueText(Steinberg::Vst::ParamID tag, float norm)
    {
        Steinberg::Vst::String128 str128;
        if (!controller || controller->getParamStringByValue(tag, norm, str128) != Steinberg::kResultOk)
            return {};
        char ascii[128] = "";
        Steinberg::UString(str128, 128).toAscii(ascii, sizeof(ascii));
        std::string text = ascii;
        Steinberg::Vst::Parameter *param = controller->getParameterObject(tag);
        if (param && param->getInfo().units[0] != 0)
        {
            Steinberg::UString(const_cast<Steinberg::Vst::TChar *>(param->getInfo().units), 128).toAscii(ascii, sizeof(ascii));
            text += std::string(" ") + ascii;
        }
        return text;
    }

    void PolyGlideEditor::syncValueBox(Steinberg::Vst::ParamID tag, float norm)
    {
        auto it = valueBoxes.find(tag);
        const auto text = valueText(tag, norm);
        if (it != valueBoxes.end() && it->second && !text.empty())
        {
            it->second->setText(text.c_str());
            it->second->invalid();
        }
    }

    void PolyGlideEditor::saveUserPreset()
    {
        if (!frame)
            return;
        if (fileDialog)
            return;
        auto selector = owned(CNewFileSelector::create(frame, CNewFileSelector::kSelectSaveFile));
        if (selector)
        {
            selector->setTitle("Save PolyGlide User Preset"); beginInPresetFolder(selector);
            selector->setDefaultExtension(CFileExtension("PolyGlide Preset", "pgpreset"));
            openFileDialog(selector, [this](const std::string &path) { savePresetFile(path); });
        }
    }

void PolyGlideEditor::savePresetFile(std::string finalPath)
{
    if (finalPath.size() < 9 || finalPath.substr(finalPath.size() - 9) != ".pgpreset")
    {
        finalPath += ".pgpreset";
    }
    std::ofstream out(fromUtf8(finalPath), std::ios::binary);
    if (out.is_open())
    {
        float vals[kNumParams] = {};
        for (int i = 0; i < kNumParams; ++i)
        {
            vals[i] = static_cast<float>(controller->getParamNormalized(static_cast<Steinberg::Vst::ParamID>(i)));
        }
        out.write(reinterpret_cast<const char *>(vals), sizeof(vals));

        if (auto *pgCtrl = dynamic_cast<PluginController *>(controller.get()))
        {
            uint8_t flags[2] = {static_cast<uint8_t>(pgCtrl->hasCustomWave[0] ? 1 : 0),
                                static_cast<uint8_t>(pgCtrl->hasCustomWave[1] ? 1 : 0)};
            out.write(reinterpret_cast<const char *>(flags), 2);
            for (int osc = 0; osc < 2; ++osc)
            {
                if (pgCtrl->hasCustomWave[osc])
                {
                    out.write(reinterpret_cast<const char *>(pgCtrl->customWaveData[osc].data()),
                              sizeof(float) * kWavetableSize);
                    char nameBuf[32] = {};
                    std::strncpy(nameBuf, pgCtrl->customWaveName[osc].c_str(), 31);
                    out.write(nameBuf, 32);
                }
            }
            pgCtrl->rememberPreset(fromUtf8(finalPath).stem().u8string());
            updatePresetName();
        }
    }
}

void PolyGlideEditor::loadWave(int oscIdx, const std::string &path)
{
    auto *pgCtrl = dynamic_cast<PluginController *>(controller.get());
    const bool loaded = pgCtrl && pgCtrl->loadWavetableFromFile(oscIdx, path);
    if (loadWaveBtn[oscIdx])
        loadWaveBtn[oscIdx]->setLabel(loaded ? "LOAD FILE" : "NO SOUND", !loaded);
    if (loaded)
    {
        pgCtrl->presetValues[(oscIdx == 0) ? kOsc1WaveId : kOsc2WaveId] = -1;      // not the wave of the preset any more
        Steinberg::Vst::ParamID waveParam = (oscIdx == 0) ? kOsc1WaveId : kOsc2WaveId;
        controller->beginEdit(waveParam);
        controller->setParamNormalized(waveParam, 1.0);
        controller->performEdit(waveParam, 1.0);
        controller->endEdit(waveParam);
        setParamNormalized(waveParam, 1.0);
        lastWaveDir = fromUtf8(path).parent_path().u8string();

        for (auto *ctrl : controls)
        {
            if (static_cast<Steinberg::Vst::ParamID>(ctrl->getTag()) == waveParam)
            {
                if (auto *menu = dynamic_cast<COptionMenu *>(ctrl))
                {
                    if (auto *entry = menu->getEntry(11))
                    {
                        entry->setTitle(pgCtrl->customWaveName[oscIdx].c_str());
                    }
                    menu->invalid();
                }
            }
        }
    }
}

// Does not wait for the dialog, so that the host keeps running
void PolyGlideEditor::openFileDialog(CNewFileSelector *selector, std::function<void(const std::string &)> chosen)
{
    if (fileDialog)
        return;
    fileDialog = selector;
    const std::weak_ptr<int> stillThere = alive;
    const bool opened = selector->run([this, stillThere, chosen](CNewFileSelector *dialog) {
        if (stillThere.expired())
            return;
        const UTF8StringPtr path = dialog->getSelectedFile(0);
        const std::string file = path ? path : "";
        fileDialog = nullptr;
        if (frame && !file.empty())
            chosen(file);
    });
    if (!opened && !stillThere.expired())
        fileDialog = nullptr;
}

void PolyGlideEditor::loadUserPreset()
{
    if (!frame)
        return;
    auto selector = owned(CNewFileSelector::create(frame, CNewFileSelector::kSelectFile));
    if (selector)
    {
        selector->setTitle("Load PolyGlide User Preset"); beginInPresetFolder(selector);
        selector->addFileExtension(CFileExtension("PolyGlide Preset", "pgpreset"));
        openFileDialog(selector, [this](const std::string &path) { loadPresetFile(path); });
    }
}

void PolyGlideEditor::loadPresetFile(const std::string &path)
{
    std::ifstream in(fromUtf8(path), std::ios::binary);
    if (in.is_open())
    {
        float vals[kNumParams] = {};
        in.read(reinterpret_cast<char *>(vals), sizeof(vals));
        if (in.gcount() == sizeof(vals))
        {
            for (int i = 0; i < kNumParams; ++i)
            {
                auto id = static_cast<Steinberg::Vst::ParamID>(i);
                controller->beginEdit(id);
                controller->setParamNormalized(id, vals[i]);
                controller->performEdit(id, vals[i]);
                controller->endEdit(id);
                setParamNormalized(id, vals[i]);
            }
            if (auto *pgCtrl = dynamic_cast<PluginController *>(controller.get()))
            {
                uint8_t flags[2] = {};
                if (in.read(reinterpret_cast<char *>(flags), 2) && in.gcount() == 2)
                {
                    for (int osc = 0; osc < 2; ++osc)
                    {
                        if (flags[osc] == 1)
                        {
                            in.read(reinterpret_cast<char *>(pgCtrl->customWaveData[osc].data()), sizeof(float) * kWavetableSize);
                            pgCtrl->hasCustomWave[osc] = true;
                            char nameBuf[32] = {};
                            if (in.read(nameBuf, 32) && in.gcount() == 32 && nameBuf[0] != '\0')
                            {
                                pgCtrl->customWaveName[osc] = nameBuf;
                            }
                            else
                            {
                                pgCtrl->customWaveName[osc] = (osc == 0) ? "Preset WAV 1" : "Preset WAV 2";
                            }
                            pgCtrl->sendWavetableToProcessor(osc);

                            Steinberg::Vst::ParamID wParam = (osc == 0) ? kOsc1WaveId : kOsc2WaveId;
                            setParamNormalized(wParam, 1.0);
                            for (auto *ctrl : controls)
                            {
                                if (static_cast<Steinberg::Vst::ParamID>(ctrl->getTag()) == wParam)
                                {
                                    if (auto *menu = dynamic_cast<COptionMenu *>(ctrl))
                                    {
                                        if (auto *entry = menu->getEntry(11))
                                        {
                                            entry->setTitle(pgCtrl->customWaveName[osc].c_str());
                                        }
                                        menu->invalid();
                                    }
                                }
                            }
                        }
                    }
                    pgCtrl->rememberPreset(fromUtf8(path).stem().u8string());
                    updatePresetName();
                }
            }
        }
    }
}

// After opening a project from an older version, which did not store the name: is it one of the presets?
void PolyGlideEditor::recognisePreset()
{
    auto *pgCtrl = dynamic_cast<PluginController *>(controller.get());
    if (!pgCtrl)
        return;
    pgCtrl->presetValues = pgCtrl->startValues;
    if (!pgCtrl->isPresetChanged())
    {
        pgCtrl->rememberPreset("");
        return;
    }
    for (auto &file : presetFiles())
    {
        std::ifstream in(file, std::ios::binary);
        if (in.read(reinterpret_cast<char *>(pgCtrl->presetValues.data()), sizeof(pgCtrl->presetValues)) && !pgCtrl->isPresetChanged())
        {
            pgCtrl->rememberPreset(file.stem().u8string());
            return;
        }
    }
    pgCtrl->rememberPreset("Own settings");
}

void PolyGlideEditor::updatePresetName()
{
    auto *pgCtrl = dynamic_cast<PluginController *>(controller.get());
    if (!pgCtrl || !loadPresetBtn)
        return;
    if (pgCtrl->presetUnknown)
        recognisePreset();
    const bool isPreset = !pgCtrl->currentPresetName.empty();
    const auto name = (isPreset ? readablePresetName(pgCtrl->currentPresetName) : std::string("Start sound")) + (pgCtrl->isPresetChanged() ? " *" : "");
    if (name == shownPreset)
        return;
    shownPreset = name;
    loadPresetBtn->setLabel(name, isPreset);
}

// Called regularly while the window is open. The knobs can also be moved by the host.
CMessageResult PolyGlideEditor::notify(CBaseObject *sender, const char *message)
{
    if (message == CVSTGUITimer::kMsgTimer)
        updatePresetName();
    return VSTGUIEditor::notify(sender, message);
}

void PolyGlideEditor::showPresetMenu()
{
    auto *pgCtrl = dynamic_cast<PluginController *>(controller.get());
    if (!frame || !pgCtrl || !loadPresetBtn)
        return;
    auto menu = makeOwned<COptionMenu>();
    menu->setStyle(COptionMenu::kMultipleCheckStyle);      // otherwise Windows shows no ticks
    SharedPointer<COptionMenu> groups[std::size(presetGroups)];
    size_t currentGroup = std::size(presetGroups);
    for (auto &file : presetFiles())
    {
        const auto name = file.stem().u8string();
        const auto groupIndex = static_cast<size_t>(presetGroup(name));
        auto &group = groups[groupIndex];
        if (!group)
        {
            group = makeOwned<COptionMenu>();
            group->setStyle(COptionMenu::kMultipleCheckStyle);
        }
        auto *item = new CCommandMenuItem(CCommandMenuItem::Desc(menuText(readablePresetName(name)).c_str()));
        item->setActions([this, path = file.u8string()](CCommandMenuItem *) { loadPresetFile(path); });
        if (name == pgCtrl->currentPresetName)
        {
            item->setChecked(true);
            currentGroup = groupIndex;
        }
        group->addEntry(item);
    }
    for (size_t g = 0; g < std::size(presetGroups); ++g)
        if (groups[g])
        {
            // The tick on the first level shows where the current preset is
            if (auto *entry = menu->addEntry(groups[g], menuText(presetGroups[g]).c_str()))
                entry->setChecked(g == currentGroup);
        }
    if (menu->getNbEntries() > 0)
        menu->addSeparator();
    auto *open = new CCommandMenuItem(CCommandMenuItem::Desc("Open file..."));
    open->setActions([this](CCommandMenuItem *) {
        if (!frame->doAfterEventProcessing([this] { loadUserPreset(); }))
            loadUserPreset();
    });
    menu->addEntry(open);
    // Further left than the button, so that the second level fits beside it
    menu->popup(frame, CPoint(loadPresetBtn->getViewSize().left - 152, loadPresetBtn->getViewSize().bottom + 2));
}

void PolyGlideEditor::changeParameter(Steinberg::Vst::ParamID tag, float value)
{
    controller->beginEdit(tag);
    controller->setParamNormalized(tag, value);
    controller->performEdit(tag, value);
    controller->endEdit(tag);
    setParamNormalized(tag, value);
    updatePresetName();
}

void PolyGlideEditor::resetControl(Steinberg::Vst::ParamID tag, bool showMenu)
{
    auto *pgCtrl = dynamic_cast<PluginController *>(controller.get());
    if (!frame || !pgCtrl || tag >= kNumParams)
        return;
    const float standard = pgCtrl->startValues[tag];
    if (!showMenu)
    {
        changeParameter(tag, standard);
        return;
    }
    auto menu = makeOwned<COptionMenu>();
    auto add = [&](const std::string &title, float value) {
        auto *item = new CCommandMenuItem(CCommandMenuItem::Desc(menuText(title + ": " + valueText(tag, value)).c_str()));
        item->setActions([this, tag, value](CCommandMenuItem *) { changeParameter(tag, value); });
        menu->addEntry(item);
    };
    add("Default", standard);
    if (!pgCtrl->currentPresetName.empty() && pgCtrl->presetValues[tag] >= 0)
        add(readablePresetName(pgCtrl->currentPresetName), pgCtrl->presetValues[tag]);
    CPoint where;
    frame->getCurrentMouseLocation(where);
    menu->popup(frame, where);
}

void PolyGlideEditor::stepPreset(int direction)
{
    auto *pgCtrl = dynamic_cast<PluginController *>(controller.get());
    const auto files = presetFiles();
    if (files.empty() || !pgCtrl)
        return;
    const int count = static_cast<int>(files.size());
    int at = direction > 0 ? -1 : count;
    for (int i = 0; i < count; ++i)
        if (files[static_cast<size_t>(i)].stem().u8string() == pgCtrl->currentPresetName)
            at = i;
    loadPresetFile(files[static_cast<size_t>((at + direction + count) % count)].u8string());
}

void PolyGlideEditor::addSectionBox(CFrame *f, CCoord x, CCoord y, CCoord w, CCoord h, const char *title)
{
    auto *box = new CViewContainer(CRect(x, y, x + w, y + h));
    box->setBackgroundColor(CColor(20, 33, 61, 255));
    f->addView(box);

    auto *lbl = new CTextLabel(CRect(x + 8, y + 4, x + w - 8, y + 22), title);
    lbl->setBackColor(CColor(0, 0, 0, 0));
    lbl->setFrameColor(CColor(0, 0, 0, 0));
    lbl->setFontColor(CColor(144, 224, 239, 255));
    lbl->setHoriAlign(kLeftText);
    lbl->setFont(kNormalFontSmaller);
    f->addView(lbl);
}

void PolyGlideEditor::addPowerToggle(CFrame *f, CCoord x, CCoord y, Steinberg::Vst::ParamID tag, const char *label)
{
    auto *toggle = new VectorToggle(CRect(x, y, x + 52, y + 18), this, tag, label, false);
    f->addView(toggle);
    controls.push_back(toggle);
}

void PolyGlideEditor::addDropdownSlot(CFrame *f, CCoord x, CCoord y, CCoord w, Steinberg::Vst::ParamID tag, const char *label)
{
    auto *menu = new COptionMenu(CRect(x, y, x + w, y + 22), this, tag);
    menu->setBackColor(CColor(11, 19, 43, 255));
    menu->setFrameColor(CColor(0, 180, 216, 200));
    menu->setFontColor(CColor(0, 229, 255, 255));
    menu->setFont(kNormalFontSmaller);

    if (auto *param = dynamic_cast<Steinberg::Vst::StringListParameter *>(controller->getParameterObject(tag)))
    {
        int count = param->getInfo().stepCount + 1;
        for (int i = 0; i < count; ++i)
        {
            Steinberg::Vst::String128 itemStr;
            param->toString(param->toNormalized(i), itemStr);
            char ascii[64] = "";
            Steinberg::UString(itemStr, 128).toAscii(ascii, sizeof(ascii));
            menu->addEntry(ascii);
        }
    }
    f->addView(menu);
    controls.push_back(menu);
}

void PolyGlideEditor::addRotaryKnob(CFrame *f, CCoord x, CCoord y, Steinberg::Vst::ParamID tag, const char *label)
{
    auto *knob = new VectorKnob(CRect(x, y, x + 44, y + 40), this, tag);
    knob->onReset = [this, tag](bool menu) { resetControl(tag, menu); };
    f->addView(knob);
    controls.push_back(knob);

    auto *edit = new CTextEdit(CRect(x - 10, y + 41, x + 54, y + 56), this, kTextEditBase + tag);
    edit->setBackColor(CColor(11, 19, 43, 220));
    edit->setFrameColor(CColor(45, 65, 95, 255));
    edit->setFontColor(CColor(0, 229, 255, 255));
    edit->setFont(kNormalFontSmaller);
    edit->setHoriAlign(kCenterText);
    f->addView(edit);
    valueBoxes[tag] = edit;

    auto *lbl = new CTextLabel(CRect(x - 8, y + 57, x + 52, y + 71), label);
    lbl->setBackColor(CColor(0, 0, 0, 0));
    lbl->setFrameColor(CColor(0, 0, 0, 0));
    lbl->setFontColor(CColor(200, 214, 229, 255));
    lbl->setFont(kNormalFontSmaller);
    f->addView(lbl);
}

void PolyGlideEditor::addVerticalSlider(CFrame *f, CCoord x, CCoord y, CCoord h, Steinberg::Vst::ParamID tag, const char *label)
{
    auto *slider = new VectorSlider(CRect(x, y, x + 44, y + h), this, tag);
    slider->onReset = [this, tag](bool menu) { resetControl(tag, menu); };
    f->addView(slider);
    controls.push_back(slider);

    auto *edit = new CTextEdit(CRect(x - 10, y + h + 2, x + 54, y + h + 17), this, kTextEditBase + tag);
    edit->setBackColor(CColor(11, 19, 43, 220));
    edit->setFrameColor(CColor(45, 65, 95, 255));
    edit->setFontColor(CColor(0, 229, 255, 255));
    edit->setFont(kNormalFontSmaller);
    edit->setHoriAlign(kCenterText);
    f->addView(edit);
    valueBoxes[tag] = edit;
    auto *lbl = new CTextLabel(CRect(x - 8, y + h + 18, x + 52, y + h + 32), label);
    lbl->setBackColor(CColor(0, 0, 0, 0));
    lbl->setFrameColor(CColor(0, 0, 0, 0));
    lbl->setFontColor(CColor(200, 214, 229, 255));
    lbl->setFont(kNormalFontSmaller);
    f->addView(lbl);
}

} // namespace PolyGlide