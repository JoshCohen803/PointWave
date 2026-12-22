#pragma once

#include "app/CommandIDs.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace pointwave
{
// Reads keyboard shortcuts exported from Reaper (Actions > Export: a .ReaperKeyMap) or
// ocenaudio (Preferences > Shortcuts > Export: an .ocensetting) and works out the
// PointWave action for each one PointWave has.
struct ImportedKey
{
    juce::CommandID command = 0;     // 0 when it needs a render preset that doesn't exist yet
    juce::KeyPress key;
    juce::String presetName;         // Reaper "Apply render preset - <name>" scripts
    juce::String from;               // what it was in the other program, for the report
};

struct KeymapImport
{
    std::vector<ImportedKey> keys;
    juce::StringArray skipped;       // shortcuts with no PointWave equivalent
    juce::String error;
};

namespace keymapimport
{
// A Windows virtual-key code (as Reaper stores it) as a JUCE key.
inline juce::KeyPress keyFromVirtualKey (int code, int flags)
{
    const int vk = code & 0x7fff;
    juce::ModifierKeys mods;
    int m = 0;
    if (flags & 0x04) m |= juce::ModifierKeys::shiftModifier;
    if (flags & 0x08) m |= juce::ModifierKeys::ctrlModifier;
    if (flags & 0x10) m |= juce::ModifierKeys::altModifier;
    mods = juce::ModifierKeys (m);

    int k = 0;
    if (vk >= 'A' && vk <= 'Z')        k = vk - 'A' + 'a';
    else if (vk >= '0' && vk <= '9')   k = vk;
    else if (vk >= 0x70 && vk <= 0x87) k = juce::KeyPress::F1Key + (vk - 0x70);
    else
    {
        switch (vk)
        {
            case 0x08: k = juce::KeyPress::backspaceKey; break;
            case 0x09: k = juce::KeyPress::tabKey; break;
            case 0x0d: k = juce::KeyPress::returnKey; break;
            case 0x1b: k = juce::KeyPress::escapeKey; break;
            case 0x20: k = juce::KeyPress::spaceKey; break;
            case 0x21: k = juce::KeyPress::pageUpKey; break;
            case 0x22: k = juce::KeyPress::pageDownKey; break;
            case 0x23: k = juce::KeyPress::endKey; break;
            case 0x24: k = juce::KeyPress::homeKey; break;
            case 0x25: k = juce::KeyPress::leftKey; break;
            case 0x26: k = juce::KeyPress::upKey; break;
            case 0x27: k = juce::KeyPress::rightKey; break;
            case 0x28: k = juce::KeyPress::downKey; break;
            case 0x2d: k = juce::KeyPress::insertKey; break;
            case 0x2e: k = juce::KeyPress::deleteKey; break;
            case 0xbb: k = '='; break;
            case 0xbd: k = '-'; break;
            case 0xbc: k = ','; break;
            case 0xbe: k = '.'; break;
            case 0xbf: k = '/'; break;
            case 0xdb: k = '['; break;
            case 0xdd: k = ']'; break;
            default:   return {};
        }
    }
    return juce::KeyPress (k, mods, 0);
}

// Reaper's built-in action IDs that have a PointWave equivalent.
inline juce::CommandID reaperAction (const juce::String& id)
{
    static const std::map<juce::String, juce::CommandID> actions {
        { "40044", CommandIDs::transportPlayStop }, { "1016", CommandIDs::transportStop }, { "1008", CommandIDs::transportPause },
        { "1013", CommandIDs::transportRecord }, { "40042", CommandIDs::transportGoToStart }, { "40043", CommandIDs::transportGoToEnd },
        { "1068", CommandIDs::transportLoop }, { "40697", CommandIDs::editDelete }, { "40006", CommandIDs::editDelete },
        { "40012", CommandIDs::clipSplit }, { "40757", CommandIDs::clipSplit }, { "40029", CommandIDs::editUndo },
        { "40030", CommandIDs::editRedo }, { "40026", CommandIDs::fileSave }, { "40022", CommandIDs::fileSaveAs },
        { "40025", CommandIDs::fileOpen }, { "40015", CommandIDs::fileRender }, { "40057", CommandIDs::editCopy },
        { "40058", CommandIDs::editPaste }, 
        { "40111", CommandIDs::viewZoomIn }, { "40112", CommandIDs::viewZoomOut }, { "40295", CommandIDs::viewZoomFit },
        { "40009", CommandIDs::clipProperties }, { "40699", CommandIDs::editCut }, { "40698", CommandIDs::editCopy },
        { "40018", CommandIDs::clipInsertFile }, { "40023", CommandIDs::fileNewSession }, { "40175", CommandIDs::clipMute },
        { "40108", CommandIDs::clipNormalize }, { "41295", CommandIDs::clipDuplicate },
        { "40416", CommandIDs::navPreviousEdge }, { "40417", CommandIDs::navNextEdge }, { "40285", CommandIDs::navTrackDown },
        { "40286", CommandIDs::navTrackUp }, { "40511", CommandIDs::clipTrimStartToCursor }, { "40512", CommandIDs::clipTrimEndToCursor },
    };
    if (auto it = actions.find (id); it != actions.end())
        return it->second;
    return 0;
}

// ocenaudio's action names that have a PointWave equivalent.
inline juce::CommandID ocenAction (const juce::String& id)
{
    static const std::map<juce::String, juce::CommandID> actions {
        { "ocencanvas.moveToBegin", CommandIDs::transportGoToStart }, { "ocencanvas.moveToEnd", CommandIDs::transportGoToEnd },
        { "ocencanvas.play", CommandIDs::transportPlayStop }, { "ocencanvas.stop", CommandIDs::transportStop },
        { "ocencanvas.pause", CommandIDs::transportPause }, { "ocencanvas.record", CommandIDs::transportRecord },
        { "ocencanvas.zoomIn", CommandIDs::viewZoomIn }, { "ocencanvas.zoomOut", CommandIDs::viewZoomOut },
        { "ocencanvas.zoomFull", CommandIDs::viewZoomFit }, { "ocencanvas.zoomSelection", CommandIDs::viewZoomSelection },
        { "ocencanvas.selectAll", CommandIDs::editSelectAll }, { "ocencanvas.selectNone", CommandIDs::editSelectNone },
        { "ocencanvas.delete", CommandIDs::editDelete }, { "ocencanvas.cut", CommandIDs::editCut },
        { "ocencanvas.copy", CommandIDs::editCopy }, { "ocencanvas.paste", CommandIDs::editPaste },
        { "ocencanvas.crop", CommandIDs::editTrim }, { "ocencanvas.loop", CommandIDs::transportLoop },
    };
    if (auto it = actions.find (id); it != actions.end())
        return it->second;
    // Not listed: match by the last part of the name ("...moveToBegin").
    const auto tail = id.fromLastOccurrenceOf (".", false, false).toLowerCase();
    for (auto& [name, command] : actions)
        if (name.fromLastOccurrenceOf (".", false, false).toLowerCase() == tail)
            return command;
    return 0;
}

inline KeymapImport fromReaper (const juce::String& text)
{
    KeymapImport result;
    std::map<juce::String, juce::String> scriptNames;   // "RS65c0..." -> "Apply render preset - Guests"

    juce::StringArray lines;
    lines.addLines (text);
    for (auto& line : lines)
    {
        juce::StringArray t;
        t.addTokens (line, " \t", "\"");
        t.removeEmptyStrings();
        if (t.size() >= 5 && t[0] == "SCR")
            scriptNames[t[3]] = t[4].unquoted().replace ("Custom: ", "").upToLastOccurrenceOf (".", false, false);
    }

    for (auto& line : lines)
    {
        juce::StringArray t;
        t.addTokens (line.upToFirstOccurrenceOf ("#", false, false), " \t", "\"");
        t.removeEmptyStrings();
        if (t.size() < 4 || t[0] != "KEY")
            continue;
        const auto comment = line.fromFirstOccurrenceOf ("#", false, false).trim();
        const auto key = keyFromVirtualKey (t[2].getIntValue(), t[1].getIntValue());
        if (! key.isValid())
        {
            result.skipped.add (comment + " (key not supported)");
            continue;
        }

        ImportedKey k;
        k.key = key;
        k.from = comment.isNotEmpty() ? comment : line;
        auto action = t[3];
        if (action.startsWith ("_RS"))
        {
            const auto name = scriptNames[action.substring (1)];
            if (name.containsIgnoreCase ("render preset"))
            {
                k.presetName = name.fromLastOccurrenceOf ("-", false, false).trim();
                result.keys.push_back (k);
            }
            else
                result.skipped.add (k.from);
            continue;
        }
        k.command = reaperAction (action);
        if (k.command != 0)
            result.keys.push_back (k);
        else
            result.skipped.add (k.from);
    }
    if (result.keys.empty() && result.skipped.isEmpty())
        result.error = "No keyboard shortcuts were found in this file.";
    return result;
}

inline KeymapImport fromOcenaudio (const juce::String& text)
{
    KeymapImport result;
    const auto json = juce::JSON::parse (text);
    const auto* list = json["br.com.ocenaudio.shortcuts"].getArray();
    if (list == nullptr)
    {
        result.error = "This doesn't look like an ocenaudio shortcuts export.";
        return result;
    }
    for (auto& item : *list)
    {
        const auto id = item["action_id"].toString();
        const auto sequence = item["key_sequence"].toString();
        const auto description = item["description"].toString().fromFirstOccurrenceOf ("/", false, false).trim();
        const auto key = juce::KeyPress::createFromDescription (sequence.toLowerCase().replace ("+", " + ").replace ("  ", " "));
        ImportedKey k;
        k.key = key;
        k.command = ocenAction (id);
        k.from = (description.isNotEmpty() ? description : id) + " (" + sequence + ")";
        if (k.command != 0 && key.isValid())
            result.keys.push_back (k);
        else
            result.skipped.add (k.from);
    }
    return result;
}

inline KeymapImport fromFile (const juce::File& file)
{
    const auto text = file.loadFileAsString();
    if (file.hasFileExtension ("ocensetting") || text.trimStart().startsWith ("{"))
        return fromOcenaudio (text);
    return fromReaper (text);
}
} // namespace keymapimport
} // namespace pointwave
