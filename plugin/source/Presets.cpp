#include "Presets.h"
#include "Parameters.h"

using namespace juce;

namespace
{
    using Values = std::vector<std::pair<String, float>>;   // param id -> plain value (choice = index, bool = 0/1)

    struct Factory
    {
        const char* name;
        Values values;
    };

    Values steps (std::initializer_list<int> onSteps)
    {
        Values v;
        for (int i = 0; i < 16; ++i)
        {
            bool on = false;
            for (int s : onSteps) on = on || (s == i);
            v.push_back ({ ParamIDs::aStep (i), on ? 1.0f : 0.0f });
            v.push_back ({ ParamIDs::aProb (i), 1.0f });
        }
        return v;
    }

    Values join (Values a, const Values& b)
    {
        a.insert (a.end(), b.begin(), b.end());
        return a;
    }

    // Choice indices used below (see Parameters.cpp):
    // rates 0 1/4, 1 1/8, 2 1/16, 3 1/32, 4 1/64 | feel 0 straight, 1 triplet, 2 dotted
    // repeats 0 Hold, 1 2, 2 3, 3 4, 4 6, 5 8 | source 0 Live, 1 Just Sung | trigger 0 manual, 1 phrase end, 2 transient, 3 pattern
    // ramp length 0 1/8 bar .. 3 1 bar | pan 0 off, 1 ping-pong, 2 spread, 3 sweep | reverse 0 off, 1 all, 2 alternate
    // B mode 0 swell, 1 reversed tail | swell on 0 phrases, 1 always | window 0 1/8, 1 1/4, 2 1/2, 3 1 bar | chop 0 off, 1 1/8, 2 1/16, 3 1/32
    const std::vector<Factory>& factories()
    {
        static const std::vector<Factory> list {
            { "Init", {} },

            { "Hook Roll 1/8 > 1/32",
              { { ParamIDs::aSource, 1 }, { ParamIDs::aRampOn, 1 }, { ParamIDs::aRampStart, 1 }, { ParamIDs::aRampEnd, 3 },
                { ParamIDs::aRampLen, 2 }, { ParamIDs::aDecay, -0.5f }, { ParamIDs::bMix, 0.35f } } },

            { "Ad-Lib 1/16 Ping-Pong",
              { { ParamIDs::aRate, 2 }, { ParamIDs::aSource, 1 }, { ParamIDs::aPanMode, 1 }, { ParamIDs::aPanAmt, 0.8f },
                { ParamIDs::aDecay, -1.5f }, { ParamIDs::aHP, 180.0f }, { ParamIDs::bOn, 0 } } },

            { "Trap Triplet Chop",
              { { ParamIDs::aRate, 1 }, { ParamIDs::aFeel, 1 }, { ParamIDs::aGate, 0.6f }, { ParamIDs::aSource, 1 },
                { ParamIDs::bOn, 0 } } },

            { "Pitch-Up Riser",
              { { ParamIDs::aRate, 2 }, { ParamIDs::aSource, 1 }, { ParamIDs::aPitch, 1.0f }, { ParamIDs::aFadeIn, 0.6f },
                { ParamIDs::aHP, 250.0f }, { ParamIDs::bMix, 0.3f } } },

            { "Tape-Stop Drop",
              { { ParamIDs::aRate, 2 }, { ParamIDs::aSource, 1 }, { ParamIDs::aPitch, -1.5f }, { ParamIDs::aPitchGlide, 1 },
                { ParamIDs::aGate, 0.55f }, { ParamIDs::aLP, 6000.0f }, { ParamIDs::bOn, 0 } } },

            { "Auto Phrase-End Echo",
              { { ParamIDs::aTrigMode, 1 }, { ParamIDs::aRate, 1 }, { ParamIDs::aRepeats, 3 }, { ParamIDs::aDecay, -3.0f },
                { ParamIDs::aPanMode, 1 }, { ParamIDs::aPanAmt, 0.5f }, { ParamIDs::bMix, 0.3f } } },

            { "Pattern Bounce 16",
              join ({ { ParamIDs::aTrigMode, 3 }, { ParamIDs::aRate, 2 }, { ParamIDs::aGate, 0.8f }, { ParamIDs::bOn, 0 } },
                    steps ({ 2, 3, 6, 7, 10, 11, 14, 15 })) },

            { "Swell Into Hook 1/2",
              { { ParamIDs::aOn, 0 }, { ParamIDs::bWindow, 2 }, { ParamIDs::bMix, 0.7f }, { ParamIDs::bDecay, 3.5f } } },

            { "Ghost Swell (Zero Latency)",
              { { ParamIDs::aOn, 0 }, { ParamIDs::bMode, 1 }, { ParamIDs::bWindow, 1 }, { ParamIDs::bMix, 0.6f },
                { ParamIDs::bDecay, 4.0f } } },

            { "Dreamy Backverb Wash",
              { { ParamIDs::aOn, 0 }, { ParamIDs::bWindow, 3 }, { ParamIDs::bSwellOn, 1 }, { ParamIDs::bDecay, 6.0f },
                { ParamIDs::bSize, 0.9f }, { ParamIDs::bMix, 0.5f }, { ParamIDs::bDamp, 5000.0f }, { ParamIDs::bWidth, 1.3f } } },

            { "Chopped Swell 1/16",
              { { ParamIDs::aOn, 0 }, { ParamIDs::bWindow, 1 }, { ParamIDs::bTrem, 2 }, { ParamIDs::bMix, 0.8f } } },

            { "Stutter Into Swell",
              { { ParamIDs::aSource, 1 }, { ParamIDs::aRampOn, 1 }, { ParamIDs::aRampStart, 1 }, { ParamIDs::aRampEnd, 3 },
                { ParamIDs::aRampLen, 2 }, { ParamIDs::bWindow, 1 }, { ParamIDs::bMix, 0.5f }, { ParamIDs::routing, 0 } } },
        };
        return list;
    }
}

PresetManager::PresetManager (AudioProcessorValueTreeState& s) : apvts (s) {}

int PresetManager::numFactory() const { return (int) factories().size(); }

String PresetManager::factoryName (int index) const
{
    return isPositiveAndBelow (index, numFactory()) ? String (factories()[(size_t) index].name) : String();
}

File PresetManager::userFolder()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory)
               .getChildFile ("Mikey Ocean").getChildFile ("Mocean Vocal FX 1").getChildFile ("Presets");
}

String PresetManager::currentName() const { return apvts.state.getProperty ("presetName", "Init").toString(); }
void PresetManager::setCurrentName (const String& n) { apvts.state.setProperty ("presetName", n, nullptr); }

void PresetManager::setPlain (const String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void PresetManager::resetToDefaults()
{
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
        {
            // Keep the capture tempo: it's a session setting, not part of a sound.
            if (rp->getParameterID() == ParamIDs::capBpm) continue;
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->getDefaultValue());
            rp->endChangeGesture();
        }
}

void PresetManager::loadFactory (int index)
{
    if (! isPositiveAndBelow (index, numFactory())) return;
    resetToDefaults();
    for (auto& [id, v] : factories()[(size_t) index].values)
        setPlain (id, v);
    setCurrentName (factories()[(size_t) index].name);
}

StringArray PresetManager::userPresetNames() const
{
    StringArray names;
    for (auto& f : userFolder().findChildFiles (File::findFiles, false, String ("*") + kExtension))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

bool PresetManager::loadUser (const String& name)
{
    const auto file = userFolder().getChildFile (name + kExtension);
    auto xml = XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;

    // Apply values parameter by parameter (keeps host automation gestures and ignores unknown/old ids).
    auto tree = ValueTree::fromXml (*xml);
    resetToDefaults();
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        auto child = tree.getChild (i);
        const auto id = child.getProperty ("id").toString();
        if (id.isEmpty() || id == ParamIDs::capBpm || id == ParamIDs::aHold || id == ParamIDs::aLatch) continue;
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) child.getProperty ("value")));
            p->endChangeGesture();
        }
    }
    setCurrentName (name);
    return true;
}

Result PresetManager::saveUser (const String& rawName)
{
    const auto name = File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return Result::fail ("Give the preset a name.");
    for (int i = 0; i < numFactory(); ++i)
        if (factoryName (i).equalsIgnoreCase (name)) return Result::fail ("That name is used by a factory preset.");

    auto folder = userFolder();
    if (! folder.createDirectory()) return Result::fail ("Could not create " + folder.getFullPathName());

    setCurrentName (name);
    auto state = apvts.copyState();
    auto xml = state.createXml();
    if (xml == nullptr || ! xml->writeTo (folder.getChildFile (name + kExtension)))
        return Result::fail ("Could not write the preset file.");
    return Result::ok();
}

Result PresetManager::deleteUser (const String& name)
{
    const auto file = userFolder().getChildFile (name + kExtension);
    if (! file.existsAsFile()) return Result::fail ("Preset not found.");
    if (! file.deleteFile()) return Result::fail ("Could not delete " + file.getFullPathName());
    return Result::ok();
}
