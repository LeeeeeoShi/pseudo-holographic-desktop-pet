"""Independent assertions against exported V5 netlists and source-data bounds.
Topology/DC reasoning only. No transient, USB certification or bench PASS.
"""
from pathlib import Path
import xml.etree.ElementTree as E,itertools,json
ROOT=Path(__file__).resolve().parent.parent
result=[]
for name in ['deskpet']:
 root=E.parse(ROOT/'checks/mainboard/power-netlist.xml').getroot()
 comp={c.get('ref'):c for c in root.findall('./components/comp')}
 members={n.get('name'):{(p.get('ref'),p.get('pin'))for p in n.findall('node')}for n in root.findall('./nets/net')}
 pn={p:net for net,mem in members.items()for p in mem}
 def same(net,*pins):
  for pin in pins:assert pn.get(pin)==net,(name,pin,net,pn.get(pin))
 same('CHG_IN',('U4','13'),('U12','5'))
 same('INPUT_OR_RAW',('U12','4'),('U3','5'),('U3','6'),('U3','7'),('U3','8'))
 same('VSYS',('U4','10'),('U4','11'))
 same('CHG_IN',('R14','1'))
 same('EN2',('R91','1'))
 same('GND',('R91','2'))
 assert comp['R14'].findtext('value') == comp['R91'].findtext('value') == '10k 1%'
 assert all(ref not in comp for ref in ['U15','U13','U23','C53','R71','C57','R89'])
 same('BRIDGE_GATE',('Q5','1'),('Q6','3'),('R86','2'))
 same('BRIDGE_DETECT',('Q6','1'),('R87','2'),('R88','1'))
 same('USB_FUSED',('R87','1'),('C5','1'),('U3','1'))
 same('BRIDGE_3V3',('Q5','3'),('U21','4'),('U21','10'),('R90','1'))
 same('GND',('U4','6'),('Q6','2'),('R88','2'),('R90','2'))
 same('EN2',('U4','5'),('R14','2'))
 same('UART_TX',('U1','35'),('U21','9'),('J4','2'))
 same('UART_RX',('U21','8'),('U1','34'),('J4','3'))
 same('VDD_3V17',('U21','7'),('Q5','2'),('R86','1'),('U5','6'))
 negative=[p for p in members['DOCK_RETURN_RAW']if p[0]=='J2'];assert negative
 assert not any(p[0]=='J2' for p in members['GND'])
 same('DOCK_RETURN_RAW',('D7','1'),('D2','2'),('C52','2'),*negative)
 same('GND',('D7','2'))
 same('DOCK_FUSED',('Q2','3'),('F2','2'))
 same('DOCK_REV',('Q2','2'),('C4','1'),('U3','3'))
 assert members['SERVICE_DM']=={('JP1','2'),('U21','2')}
 assert members['SERVICE_DP']=={('JP2','2'),('U21','1')}
 same('PORT_DM',('JP1','1'),('J1','A7'),('J1','B7'))
 same('PORT_DP',('JP2','1'),('J1','A6'),('J1','B6'))
 assert comp['R17'].findtext('value')=='4.42k 1%'
 assert comp['R70'].findtext('value')=='95.3k 1%'
 ilim=[1330/(4420*1.01)*1000,1525/4420*1000,1720/(4420*.99)*1000]
 def pins(ref,ns):
  for i,n in enumerate(ns.split(),1):
   if n!='-':same(n,(ref,str(i)))
 def part(ref,mpn,code):
  fields={f.get('name'):f.text for f in comp[ref].findall('fields/field')}
  assert (fields['MPN'],fields['LCSC'])==(mpn,code),ref
 def val(r,v):assert comp[r].findtext('value')==v,(r,comp[r].findtext('value'))
 part('U12','SGM2521AYS8G/TR','C5153387')
 pins('U12','GND INPUT_SS INPUT_ENUV INPUT_OR_RAW CHG_IN - INPUT_ILIM INPUT_OVP')
 assert pn['U12','6'].startswith('unconnected-')
 pins('U3','USB_FUSED GND DOCK_REV GND INPUT_OR_RAW INPUT_OR_RAW INPUT_OR_RAW INPUT_OR_RAW')
 pins('U5','VSYS VSYS GND FB - VDD_3V17 SW_L2 GND SW_L1 VSYS')
 pins('F1','USB_RAW USB_FUSED');pins('F2','DOCK_RAW DOCK_FUSED')
 pins('D2','DOCK_FUSED DOCK_RETURN_RAW');pins('Q2','DOCK_G DOCK_REV DOCK_FUSED')
 pins('D6','DOCK_REV DOCK_G');pins('J3','BAT GND NTC_SENS')
 for q in ('A4','A9','B4','B9'):same('USB_RAW',('J1',q))
 for r in ['C4','C5']:part(r,'CL10B105KA8NNNC','C29936')
 for r in ['R23','R95']:part(r,'RT0603BRD07220KL','C861231')
 part('R24','RT0603BRD0741K2L','C705776');part('R70','0603WAF9532T5E','C23267')
 part('C56','CL10C331JB8NNNC','C1664')
 for ref,nets in {'R93':'INPUT_OR_RAW INPUT_ENUV','R94':'INPUT_ENUV GND','R95':'INPUT_OR_RAW INPUT_OVP','R96':'INPUT_OVP GND','R70':'INPUT_ILIM GND','C56':'INPUT_SS GND','C51':'INPUT_OR_RAW GND','R23':'VDD_3V17 FB','R24':'FB GND','R17':'ILIM GND'}.items():pins(ref,nets)
 for r,v in {'R23':'220k 0.1%','R24':'41K2','R95':'220k 0.1%','R96':'68.1k 1%','R93':'100k','R94':'100k','C56':'330p 50V 5%','D2':'SMF12CA','R87':'100k','R88':'100k'}.items():val(r,v)
 # Steady state only. 60 K excursion from 25 C. 25/100 ppm/K are model inputs.
 def divider(ref,bot,tol,bias):
  def calc(v,a,b,i):
   rt=220000*a
   return v*(1+rt/(bot*b))+i*rt
  return [round(calc(ref[0],.9975,1+tol,-bias),6),round(calc(ref[1],1,1,0),6),round(calc(ref[2],1.0025,1-tol,bias),6)]
 ovp=divider([1.35,1.39,1.42],68100,.016,100e-9)
 main=divider([.495,.500,.505],41200,.0025,100e-9)
 assert 5.5<ovp[0]<ovp[2]<6.4 and 3<main[0]<main[2]<3.3
 display=None
 if name=='deskpet':
  part('U22','TPS61023DRLR','C919459');part('L2','PTHS252010-1R0M','C49333069');part('R98','0603WAF3302T5E','C4216')
  pins('U22','LCD_BOOST_FB VSYS VSYS GND LCD_BOOST_SW LCD_4V6')
  pins('J5','LCD_4V6 GND LCD_CS LCD_RST LCD_DC LCD_IO0 LCD_SCK BACKLIGHT LCD_MISO')
  for ref,nets in {'L2':'VSYS LCD_BOOST_SW','R97':'LCD_4V6 LCD_BOOST_FB','R98':'LCD_BOOST_FB GND','C58':'VSYS GND','C59':'VSYS GND','C60':'LCD_4V6 GND','C61':'LCD_4V6 GND'}.items():pins(ref,nets)
  val('R97','220k 0.1%');val('R98','33k 1%')
  assert 'OPEN' in comp['J5'].findtext('fields/field[@name="AssemblyNote"]')
  display=divider([.580,.595,.610],33000,.016,20e-9)
  assert 3.3<display[0]<display[-1]<5
 else:
  assert 'U22' not in comp
  same('LCD_2V8',('J5','12'));same('VDD_3V17',('J5','13'))
 result.append(dict(board=name,netlist_checks='pass',manufacturing_release=False,
  usb_data_pair=[dict(orientation=o,JP1=dm,JP2=dp,complete=bool(dm and dp),vbus_independent=True)for o,dm,dp in itertools.product(['A','B'],[0,1],[0,1])],
  ovp_rising_V=ovp,main_forced_PWM_V=main,display_PWM_V=display,
  assumptions='±60 K from 25 °C, top resistors and 41.2k ±0.1%, 25 ppm/K, other divider bottoms ±1% 100 ppm/K. Display FB leakage ±20 nA is a 25 °C model only. No PFM upper bound, ripple, start-up or transient guarantee.',
  SGM_at_exact_95k3_A=[.704,.943,1.172],typical_soft_start_5V_ms=200400*5*330e-12*1000,
  BQ_programmed_input_mA=ilim,USB_budget_before_upstream_mA=500-ilim[-1],
  unresolved=['EN1 low and EN2 biased high regardless of USB state. No configured current/descriptor or suspend gating. Do not claim batteryless host flashing.',
   'D7 max 0.33V at 700mA/25C gives 4.42V at 4.75V before further losses in that stress case, below 4.5V U12 spec. Recalculate for actual source, current, contacts and temperature.',
   'Check common ground reversal, USB-only, magnetic-only and simultaneous sources for backfeed including cable shields, hotplug, storage and reverse leakage.',
   'OVP delay 8us typical is not a guaranteed maximum. Verify downstream surge, TVS energy, eFuse SOA and OCP resistor tolerance.',
   'No measured flash, full-temp, charge, headset or LCD performance. Verify effective MLCC capacitance.'],
  sources=['https://www.ti.com/lit/ds/symlink/bq24073.pdf','https://www.ti.com/lit/ds/symlink/tps61023.pdf','https://www.ti.com/lit/ds/symlink/tps63802.pdf','https://assets.nexperia.com/documents/data-sheet/PMEG3010ER.pdf',comp['U12'].findtext('datasheet') or comp['U12'].findtext('fields/field[@name="Datasheet"]')]))
 print(name,ovp,main,display,ilim)
(ROOT/'checks/mainboard/reproduced-input-review.json').write_text(json.dumps(result,ensure_ascii=False,indent=2))
