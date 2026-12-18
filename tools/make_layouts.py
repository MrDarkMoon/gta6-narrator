#!/usr/bin/env python3
"""Add Screen Narration to the social media app, from your own copy of the game.

Usage: make_layouts.py <vicerpf> <game folder> <mod folder>
Reads four layouts out of data.rpf with vicerpf, adds the game's own "narrate on focus" block to each,
and packs the changed data.rpf into <mod folder>/rpf. The game folder is only read.
"""
import os, subprocess, sys, tempfile

BASE = 'data.rpf/data/ui/ui_content.rpf/phone/app_social_media/controls'
ADD = {
    'list_item_media_card': ['GRD_Post.GRD_Profile.TXT_Username', 'GRD_Post.TXT_Caption', 'GRD_Post.SP_Location.TXT_Location'],
    'list_item_profile_media_card': ['GRD_Post.TXT_Caption', 'GRD_Post.SP_Location.TXT_Location'],
    'list_item_comment': ['PAN_Content_Container.GRD_Content.TXT_Username_Text', 'PAN_Content_Container.GRD_Content.TXT_Comment'],
    'list_item_social_action': ['TXT_Action_Text'],
}


def add_narration(xml, paths):
    if 'Narration' in xml:
        raise SystemExit('this layout already has narration: a different game version?')
    at = xml.index('</Behaviors>')  # the root's behaviour list comes first in each file
    pad = xml[:at].rsplit('\n', 1)[1]
    sources = ''.join(f'''{pad}      <Item type="rage__fwuiNarrationSourceUIObject">
{pad}        <Context>
{pad}          <PathType>PATH_LOCAL</PathType>
{pad}          <Path>{p}</Path>
{pad}        </Context>
{pad}      </Item>
''' for p in paths)
    return f'''{xml[:at]}  <Item type="rage__fwuiNarrationSourceOnFocusBehavior">
{pad}    <FocusSources>
{sources}{pad}    </FocusSources>
{pad}  </Item>
{pad}{xml[at:]}'''


def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    tool, game, mod = (os.path.abspath(a) for a in sys.argv[1:])
    with tempfile.TemporaryDirectory() as tmp:
        for name, paths in ADD.items():
            out = os.path.join(tmp, 'read', name)
            subprocess.run([tool, 'convert', '--exe', os.path.join(game, 'game_scarlett_master.exe'),
                            os.path.join(game, BASE, name + '.zmt'), '-o', out], check=True, stdout=subprocess.DEVNULL)
            found = [os.path.join(d, f) for d, _, fs in os.walk(out) for f in fs if f.endswith('.xml')]
            found += [out] if os.path.isfile(out) else []
            if len(found) != 1:
                raise SystemExit(f'{name}: expected one layout from vicerpf, got {len(found)}')
            dst = os.path.join(tmp, 'layouts', BASE, name + '.zmt.xml')
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(found[0], encoding='utf-8') as f, open(dst, 'w', encoding='utf-8') as g:
                g.write(add_narration(f.read(), paths))
        layouts = os.path.join(tmp, 'layouts')
        subprocess.run([tool, 'mod', 'check', game, layouts], check=True)
        subprocess.run([tool, 'mod', 'pack', game, layouts, '-o', os.path.join(mod, 'rpf')], check=True)


if __name__ == '__main__':
    main()
