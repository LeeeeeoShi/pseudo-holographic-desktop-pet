"""Netlist and DC threshold verification; explicitly not a transient/bench test."""
from pathlib import Path
import xml.etree.ElementTree as E
import re, json

ROOT = Path(__file__).resolve().parent.parent
results = []
for name in ['deskpet']:
    root = E.parse(ROOT/'checks/mainboard/input-path-netlist.xml').getroot()
    comps = {c.get('ref'): c for c in root.findall('./components/comp')}
    pn = {(p.get('ref'), p.get('pin')): n.get('name')
          for n in root.findall('./nets/net') for p in n.findall('node')}
    for pin, net in [(('R14','1'),'CHG_IN'), (('R14','2'),'EN2'),
                     (('R91','1'),'EN2'), (('R91','2'),'GND'),
                     (('U4','5'),'EN2'), (('U4','6'),'GND')]:
        assert pn[pin] == net, (name, pin, pn[pin])
    for ref in ['R14','R91']:
        assert comps[ref].findtext('value') == '10k 1%'
    # Prove ability to cross the specified VIH=1.4V threshold using the
    # datasheet's 10uA maximum at that threshold, rather than claiming it is
    # a guaranteed leakage limit at every voltage.
    available_at_VIH = (4.35-1.4)/10100 - 1.4/9900
    assert available_at_VIH > 10e-6
    max_unloaded_voltage = 6.18*10100/(9900+10100)
    assert max_unloaded_voltage < 6.0
    assert all('BAT' not in pn[(ref,'1')] for ref in ['R14','R91'])
    pulldown = 'R35' if name == 'badge' else 'R92'
    assert pn[(pulldown,'1')] == 'BACKLIGHT'
    assert pn[(pulldown,'2')] == 'GND'
    assert comps[pulldown].findtext('value') == '100k'
    checked = []
    for ref, c in comps.items():
        if not ref.startswith('R'): continue
        fields = {f.get('name'): f.text for f in c.findall('./fields/field')}
        m = re.fullmatch(r'0603WAF(\d{4})T5E', fields.get('MPN',''))
        if not m: continue
        code = m[1]
        expected = int(code[:3])*10**int(code[3])
        value = c.findtext('value').split()[0].lower().replace('r','')
        if re.fullmatch(r'\d+k\d+', value): value = value.replace('k','.')+'k'
        actual = float(value[:-1])*1000 if value.endswith('k') else float(value)
        assert actual == expected, (name, ref, actual, expected)
        checked.append(ref)
    results.append({'board': name, 'netlist_checks': 'pass',
        'EN2_available_current_at_1p4V_uA': available_at_VIH*1e6,
        'EN2_threshold_sink_max_uA': 10,
        'EN2_unloaded_upper_bound_at_CHG_IN_6p18_V': max_unloaded_voltage,
        'input_condition': 'BQ IN within its guaranteed operating range; protected steady-state CHG_IN assumed <=6.18V. This does not approve the P14 full-temperature/transient bounds.',
        'backlight_default': 'external 100k pull-down, independent of application firmware',
        'resistor_MPN_value_checked_refs': checked,
        'not_measured': ['batteryless USB enumeration/ROM entry/full flash/readback',
            'USB100/configured/suspend state policy', 'startup peak load and supply dips',
            'NTC absent disables charging but must not disable OUT',
            'CH343 3.0-3.6V supply including PFM ripple/Q5 drop',
            'USB-C both orientations and all four JP1/JP2 combinations'],
        'manufacturing_release': False,
        'sources': ['https://www.ti.com/lit/ds/symlink/bq24073.pdf',
                    'https://www.lcdwiki.com/res/MSP2807/MSP2807-2.8-SPI.pdf',
                    'https://www.lcsc.com/product-detail/C23162.html']})
(ROOT/'checks/mainboard/reproduced-batteryless-review.json').write_text(json.dumps(results,ensure_ascii=False,indent=2))
for r in results:
    print(r['board'], 'PASS DC threshold/netlist only;', len(r['resistor_MPN_value_checked_refs']), 'resistor identities checked')
