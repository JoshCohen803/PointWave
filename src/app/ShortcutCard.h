#pragma once

#include "ui/PointWaveLookAndFeel.h"

namespace pointwave
{
// A printable card of the keyboard shortcuts as they are set now (including your own keys and
// render presets): an HTML page, grouped by menu, that opens in the browser ready to print.
inline juce::File writeShortcutCard (juce::ApplicationCommandManager& commands, const juce::String& version)
{
    auto escape = [] (const juce::String& s) { return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;"); };

    juce::String sections;
    for (const auto& category : commands.getCommandCategories())
    {
        juce::String rows;
        for (auto id : commands.getCommandsInCategory (category))
        {
            const auto* info = commands.getCommandForID (id);
            if (info == nullptr || (info->flags & juce::ApplicationCommandInfo::hiddenFromKeyEditor) != 0)
                continue;
            const auto keys = commands.getKeyMappings()->getKeyPressesAssignedToCommand (id);
            if (keys.isEmpty())
                continue;
            juce::StringArray keyText;
            for (const auto& k : keys)
                keyText.add ("<kbd>" + escape (PointWaveLookAndFeel::prettyShortcut (k.getTextDescription())) + "</kbd>");
            rows << "<tr><td>" << escape (info->shortName.upToFirstOccurrenceOf ("...", false, false)) << "</td><td class=\"k\">"
                 << keyText.joinIntoString (" ") << "</td></tr>\n";
        }
        if (rows.isNotEmpty())
            sections << "<section><h2>" << escape (category) << "</h2><table>\n" << rows << "</table></section>\n";
    }

    juce::String html;
    html << "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>PointWave keyboard shortcuts</title><style>\n"
         << "body{font-family:'Segoe UI',sans-serif;font-size:10.5pt;color:#1d2330;margin:18px 24px}\n"
         << "header{display:flex;justify-content:space-between;align-items:baseline;border-bottom:3px solid #1E5BA8;margin-bottom:10px}\n"
         << "h1{font-size:18pt;margin:0 0 4px;color:#1E5BA8} h1 span{color:#C8202E}\n"
         << ".meta{color:#5a6372;font-size:9pt}\n"
         << "main{column-count:3;column-gap:22px}\n"
         << "section{break-inside:avoid;padding-bottom:12px}\n"
         << "h2{font-size:11pt;color:#1E5BA8;margin:0 0 3px;border-bottom:1px solid #c9d3e3}\n"
         << "table{width:100%;border-collapse:collapse} td{padding:1.5px 0;vertical-align:top} td.k{text-align:right;white-space:nowrap;padding-left:8px}\n"
         << "kbd{font-family:'Segoe UI',sans-serif;font-size:9pt;font-weight:600;background:#eef2f8;border:1px solid #c3cddd;border-radius:4px;padding:0 5px}\n"
         << "@media print{body{margin:0} .noprint{display:none}}\n"
         << "</style></head><body>\n"
         << "<header><h1>Point<span>Wave</span> keyboard shortcuts</h1><div class=\"meta\">PointWave " << escape (version) << " &middot; "
         << juce::Time::getCurrentTime().formatted ("%d %b %Y") << " &middot; change them in Help &gt; Keyboard Shortcuts"
         << " <button class=\"noprint\" onclick=\"window.print()\">Print</button></div></header>\n"
         << "<main>\n" << sections << "</main></body></html>\n";

    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWave Shortcut Card.html");
    file.replaceWithText (html);
    return file;
}
} // namespace pointwave
