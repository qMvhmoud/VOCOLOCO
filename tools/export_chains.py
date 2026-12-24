#!/usr/bin/env python3
"""Build a portable VOCOLOCO bank from the recovered tables and C++ loader."""
from pathlib import Path
import argparse
import collections
import json
import math
import os
import re
import struct
import subprocess
import tempfile
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[1]
CATEGORIES = ["Arabic Pop", "English Pop", "Arabic Rap", "English Rap", "LOCO FX", "Backgrounds"]
MODES = ["Lead", "Hook", "Adlib"]
KEEP = ["inGain", "bypass", "gateOn", "gateThr", "key", "scale", "limOn"]
# Group fields in signal order from Engine::sub. The first field of each effect is its switch.
STAGES = [
    ("Tune", "tuneOn retune tuneAmt human", "Speed|Amount|Humanize"),
    ("Voice shift", "voiceOn pitch formant voiceMix", "Pitch|Formant|Mix"),
    ("Equalizer", "eqOn hpf low mud pres air", "Low cut|190 Hz shelf|380 Hz|3.6 kHz|10 kHz shelf"),
    ("De-esser", "deOn deFreq deAmt", "Frequency|Amount"),
    ("Compressor", "compOn comp compAtk compRel compPar", "Amount|Attack|Release|Mix"),
    ("Drive", "satOn satType drive satMix", "Type|Drive|Mix"),
    ("Lo-fi", "lofiOn lofiLo lofiHi crush", "Low cut|High cut|Crush"),
    ("Harmony", "harOn harA harB harMix harForm harThick", "Left|Right|Mix|Formant|Thickness"),
    ("Doubler", "dblOn dblDet dblWidth dblMix", "Detune|Width|Mix"),
    ("Chorus", "choOn choRate choDepth choMix", "Rate|Depth|Mix"),
    ("Flanger", "flaOn flaRate flaDepth flaFb flaMix", "Rate|Depth|Feedback|Mix"),
    ("Phaser", "phaOn phaRate phaDepth phaFb phaMix", "Rate|Depth|Feedback|Mix"),
    ("Tremolo / pan", "treOn treMode treRate treDepth", "Mode|Rate|Depth"),
    ("Delay", "dlyOn dlyTime dlyFb dlyTone dlyPing dlyMix dlyDuck", "Time|Feedback|Tone|Ping-pong|Mix|Duck"),
    ("Reverb", "revOn revType revSize revPre revTone revMix revDuck", "Type|Size|Pre-delay|Tone|Mix|Duck"),
    ("Output", "outGain", "Trim"),
]
def records(table):
    for line in (ROOT / 'data' / table).read_text(encoding='utf-8').splitlines()[1:]:
        row = line.split('{', 1)[1].rsplit('}', 1)[0]
        yield json.loads('[' + re.sub(r'(-?\d+\.\d+)f(?=,|$)', r'\1', row) + ']')

def number(x):
    # Shortest decimal that decodes to the identical binary32 value.
    if x == int(x):
        return int(x)
    for places in range(10):
        y = round(x, places)
        if struct.pack('f', y) == struct.pack('f', x):
            return y
    return x

def expand():
    # Keep one implementation of the recipe grammar and the two vibe transforms.
    with tempfile.TemporaryDirectory() as td:
        path = Path(td)
        (path/'dump.cpp').write_text('''#include "Presets.h"
#include <cstdio>
int main() {
    for (size_t i = 0; i < voco::factoryPresets.size(); ++i)
        for (int v = 0; v < 3; ++v) {
            const auto row = voco::loadFactory(i, v);
            if (std::fwrite(row.data(), sizeof(float), row.size(), stdout) != row.size()) return 1;
        }
}''')
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-Isrc',
                        str(path/'dump.cpp'), 'src/Presets.cpp', '-o', str(path/'dump')],
                       check=True, cwd=ROOT)
        result = subprocess.check_output([path/'dump'])
    assert len(result) == 271 * 3 * 80 * 4
    return iter(struct.iter_unpack('=80f', result))

def derived(v):
    """Practical equivalents for the settings that are percentages in the UI."""
    d = {}
    if v['tuneOn']:
        d['tuneOn'] = {'Base retune': f"{.6 + 220*(1-v['retune']/100)**2.2:.2f} ms"}
    if v['eqOn']:
        d['eqOn'] = {'Q in band order': '0.71 / 0.70 / 1.00 / 0.80 / 0.70'}
    if v['compOn']:
        a = v['comp']/100
        threshold, ratio = -12 - 24*a, 1.5 + 6.5*a
        d['compOn'] = {'Threshold': f'{threshold:.2f} dB', 'Ratio': f'{ratio:.3f}:1',
                       'Knee': '8 dB', 'Makeup': f'{-.42*a*threshold*(1-1/ratio):+.2f} dB'}
    if v['satOn']:
        d['satOn'] = {'Pre-drive': f"{v['drive']*(.34 if v['satType']==3 else .26):+.2f} dB"}
    if v['revOn']:
        a, b = [(.2,.7),(.5,2.6),(1.2,5.5),(2,7)][v['revType']]
        d['revOn'] = {'Nominal decay': f"{a+b*v['revSize']/100:.2f} s"}
    return d

def formatted(param, value):
    if param['choices']:
        return param['choices'][int(value)]
    unit = param['unit']
    sign = '+' if value > 0 and unit in ['dB','st'] else ''
    return f"{sign}{round(value, 4):g}{'' if unit == '%' else ' '}{unit}"

def display(variant, specs, stages):
    lines = []
    step = 0
    v = variant['values']
    for group in stages:
        switch = group['switch']
        if switch and not v[switch]:
            continue
        detail = '   |   '.join(f"{label} {formatted(specs[k],v[k])}" for k,label in group['fields'].items())
        step += 1
        lines += [f"{step:02d}  {group['name']}", '    ' + detail]
        info = variant['derived'].get(switch)
        if info:
            lines.append('    Calculated     ' + '   |   '.join(k + ' ' + x for k,x in info.items()))
        if switch == 'dlyOn':
            t = v['dlyTime']
            timing = ['85 ms', '135 ms', '1/4 beat', '1/3 beat', '1/2 beat', '3/4 beat', '1 beat', '1.5 beats', '2 beats'][t]
            lines.append('    Timing         ' + timing + (' at the session tempo' if t > 1 else ' fixed'))
        lines.append('')
    return lines

def write(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding='utf-8')

def build(out):
    out.mkdir(parents=True, exist_ok=False)
    specs = {k:dict(name=name, minimum=lo, maximum=hi, default=default, unit=unit,
                    choices=choices.split('|') if choices else [], stored=k not in KEEP)
             for k,name,lo,hi,default,unit,choices in records('Parameters.inc')}
    stages = []
    for name,ids,labels in STAGES:
        fields = ids.split()
        switch = fields.pop(0) if len(fields) > 1 else None
        assert len(fields) == len(labels.split('|'))
        stages.append(dict(name=name, switch=switch, fields=dict(zip(fields, labels.split('|')))))
    keys = [k for k in specs if k not in KEEP]
    assert len(keys) == 73 and set(keys) == {k for _,ids,_ in STAGES for k in ids.split()}
    rows = expand()
    items = []
    for i, (cat, name, keywords, recipe, trim) in enumerate(records('Factory.inc'), 1):
        category = CATEGORIES[cat]
        safe = re.sub(r'\s*[/\\:*?"<>|]+\s*', ' - ', name)
        stem = f'{i:03d} - {safe}'
        item = dict(number=i, category=category, name=name, keywords=keywords, recipe=recipe,
                    leadTrimDB=trim, variants={})
        text = [f'{name}    /    {category}    /    VOCOLOCO 1.1.0', '',
                'Only enabled modules are shown. Set key and scale for the song.',
                'Input, gate, bypass and limiter also stay under session control.',
                'Calculated equivalents come from the reconstructed DSP. One beat is a quarter note.',
                'Delay and reverb are additive returns. The delay also feeds the reverb.',
                'Lead is the factory recipe. Hook and Adlib are generated from it.', '']
        for mode in MODES:
            values = {k:number(x) for k,x in zip(specs,next(rows)) if k not in KEEP}
            for k, x in values.items():
                spec = specs[k]
                assert math.isfinite(x) and spec['minimum'] <= x <= spec['maximum']
                if spec['choices']:
                    assert int(x) == x
            if mode == 'Lead':
                assert number(values['outGain']) == trim
            rel = f'Voco/{category}/{stem} - {mode}.voco'
            xml = ET.Element('VOCOLOCO_PRESET', {key:str(v) for key,v in values.items()})
            write(out/rel, '<?xml version="1.0" encoding="UTF-8"?>\n' + ET.tostring(xml, encoding='unicode')+'\n')
            active = [s['name'] for s in stages if s['switch'] and values[s['switch']]]
            variant = dict(file=rel, enabled=active, values=values, derived=derived(values))
            item['variants'][mode] = variant
            text += [mode.upper(), '=' * 64, ''] + display(variant, specs, stages)
        write(out / 'Chains' / category / (stem + '.txt'), '\n'.join(text))
        items.append(item)
    assert len(items) == 271 and len(list(out.rglob('*.voco'))) == 813
    data = dict(version='1.1.0', categories=CATEGORIES, modes=MODES, sessionControls=KEEP,
                parameters=specs, stages=stages, presets=items)
    write(out/'bank.json', json.dumps(data, ensure_ascii=False, indent=2)+'\n')
    html = (ROOT/'tools/chain_browser.html').read_text(encoding='utf-8')
    packed = json.dumps(data,ensure_ascii=False,separators=(',',':')).replace('<',r'\u003c')
    assert html.count('@@BANK@@') == 1
    write(out/'index.html',html.replace('@@BANK@@',packed))
    counts = collections.Counter(x['category'] for x in items)
    write(out/'README.txt', '''VOCOLOCO 1.1.0  /  Factory vocal chains

Open index.html in your browser. It works offline and contains the full bank.
Choose a preset and switch between Lead, Hook and Adlib. The BPM field translates
synced times into milliseconds for display only. Set the project tempo in your DAW.

Voco/        813 .voco XML presets grouped into six categories.
Chains/      271 plain-text sheets showing enabled modules for all three versions.
bank.json    Original recipe strings, 73 saved parameters per version, choice
             labels, effect order and calculated settings. Choices start at 0.

''' + '\n'.join(f'{counts[c]:3d}   {c}' for c in CATEGORIES) + '''

Lead uses the stored recipe and output trim. Hook and Adlib are computed using
the recovered 1.1.0 modifier rules. The names are VOCOLOCO preset labels.
They do not establish which effects any artist uses in the studio.

In VOCOLOCO Study, choose Open and select a .voco file. Choose the desired
version directly. These files already include the variant adjustments. Input
gain, bypass, gate switch and threshold, key, scale and limiter are preserved.
The original VOCOLOCO .voco layout was inferred from the Mac VST3. Loading
these exports in the original commercial plugin has not been tested.

The text sheets show controls in processing order. Reverb and delay use additive
returns. Calculated timings, gain, ratio, threshold and EQ Q values are based on
the reconstructed engine. They can help translate a chain to another processor.
The .voco files use VOCOLOCO IDs and cannot be loaded as generic DAW presets.
''')
    archive = out.parent / (out.name + '.zip')
    with zipfile.ZipFile(archive, 'x', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for path in sorted(out.rglob('*')):
            if path.is_file() and not path.name.startswith('.'):
                z.write(path, 'VOCOLOCO Presets/' + path.relative_to(out).as_posix())
    print(f'Wrote {len(items)} chains and {len(items)*len(MODES)} settings files to {out} and {archive}')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', nargs='?', default=ROOT/'Presets',type=Path,help='New folder for the exports')
    build(parser.parse_args().out)
