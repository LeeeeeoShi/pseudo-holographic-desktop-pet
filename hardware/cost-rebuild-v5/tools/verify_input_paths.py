"""Independent assertions against exported V5 netlists and source-data bounds.
Topology/DC reasoning only. No transient, USB certification or bench PASS.
"""
from pathlib import Path
import xml.etree.ElementTree as E,itertools,json
ROOT=Path(__file__).resolve().parent.parent
result=[]
for name in ['deskpet']:
 root=E.parse(ROOT/'checks/mainboard/input-path-netlist.xml').getroot()
 comp={c.get('ref'):c for c in root.findall('./components/comp')}
 members={n.get('name'):{(p.get('ref'),p.get('pin'))for p in n.findall('node')}for n in root.findall('./nets/net')}
 pn={p:net for net,mem in members.items()for p in mem}
 def same(net,*pins):
  for pin in pins:assert pn.get(pin)==net,(name,pin,net,pn.get(pin))
 same('CHG_IN',('U4','13'),('U3','5'),('U3','6'),('U3','7'),('U3','8'))
 same('VSYS',('U4','10'),('U4','11'))
 same('CHG_IN',('R14','1'))
 same('EN2',('R91','1'))
 same('GND',('R91','2'))
 assert comp['R14'].findtext('value') == comp['R91'].findtext('value') == '10k 1%'
 assert all(ref not in comp for ref in ['U15','U22','U23','C53','C56','C57','R89'])
 same('BRIDGE_GATE',('Q5','1'),('Q6','3'),('R86','2'))
 same('BRIDGE_DETECT',('Q6','1'),('R87','2'),('R88','1'))
 same('USB_5V',('R87','1'),('U12','8'),('U3','1'))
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
 same('DOCK_REV',('Q2','2'),('U13','1'))
 assert members['SERVICE_DM']=={('JP1','2'),('U21','2')}
 assert members['SERVICE_DP']=={('JP2','2'),('U21','1')}
 same('PORT_DM',('JP1','1'),('J1','A7'),('J1','B7'))
 same('PORT_DP',('JP2','1'),('J1','A6'),('J1','B6'))
 assert comp['R17'].findtext('value')=='4.42k 1%'
 assert comp['R70'].findtext('value')==comp['R71'].findtext('value')=='10k 1%'
 ilim=[1330/(4420*1.01)*1000,1525/4420*1000,1720/(4420*.99)*1000]
 ocp=[5.6/10.1*.85*1000,5.6/10*1000,5.6/9.9*1.15*1000]
 assert ilim[-1]<ocp[0]
 bridge_gate=[4.35*.99/(1.01+.99),6.18*1.01/(.99+1.01)]
 assert bridge_gate[0]>1.45 and bridge_gate[-1]<12
 result.append({'product':name,'netlist_checks':'pass',
  'USB_bridge_power':'VSYS -> TPS63802 VDD_3V17 -> Q5 (USB presence controlled) -> CH343K VDD5/V3. VIO directly on VDD_3V17. All loads inside U4 input regulation.',
  'U4_programmed_input_mA_min_typ_max':ilim,
  'P14_overcurrent_trip_mA_at_25C_min_typ_max':ocp,
  'P14_min_trip_minus_U4_max_mA':ocp[0]-ilim[-1],
  'USB_500mA_continuous_budget_remaining_for_upstream_circuits_mA':500-ilim[-1],
  'USB_budget_limitations':['Upstream protection IQ/TVS leakage current maximum across temperature still needs confirmation',
   'P14 OCP is a fault trip with blanking/hiccup; it is not a continuous 500mA USB current regulator',
   'No host enumeration/suspend policy yet: this is not USB100 or USB-suspend compliance',
   'Batteryless firmware startup/flash peak-load testing still required'],
  'Q6_gate_V_at_USB_4p35_to_6p18_Rtol1pct':bridge_gate,
  'magnetic_reverse_reasoning':[
   'Normal isolated source: positive through Q2/U13/OR; current returns GND -> D7 anode -> D7 cathode -> raw negative',
   'Reversed shared-ground source: raw negative is +5V and raw positive is external ground; D7 reverse biased, no direct +5V to USB-ground wire',
   'Reversed isolated source: positive-PMOS body diode blocks negative raw-positive; return diode alone cannot form a DC loop',
   'Finite leakage, hot-plug stored energy, incorrect magnet alignment, TVS-fuse energy and full-temperature behavior remain to verify'],
  'magnetic_drop_at_25C_datasheet_V_max_at_100mA':.260,
  'magnetic_drop_at_25C_datasheet_V_max_at_700mA':.330,
  'magnetic_drop_limitations':'Values are for exact Nexperia PMEG3010ER. They exclude other series parts and are not full-temperature limits. DPM/low-input charging must be tested.',
  'UART_isolation':'CH343 documented independent VIO power domain: VIO stays on MCU rail. Datasheet section 5.2 states no VIO reverse current into VDD5/V3 when both are at 0V. No redundant external buffers/LDO.',
  'UART_unverified':['VDD_3V17 regulation/PFM ripple/droop including Q5 drop must stay within CH343 3.0-3.6V supply range','Measure VDD5/V3 discharge and backflow at USB unplug; assess all DTR/RTS retained states and reset behavior'],
  'UART_source':'https://www.wch.cn/downloads/CH343DS1_PDF.html',
  'jumper_logical_truth_table':[{'JP1':int(a),'JP2':int(b),'complete_pair':a and b}for a,b in itertools.product([False,True],repeat=2)],
  'approved_for_manufacture':False})
(ROOT/'checks/mainboard/reproduced-input-review.json').write_text(json.dumps(result,ensure_ascii=False,indent=2))
for r in result:print(r['product'],'topology PASS','U4 input mA',[round(v,3)for v in r['U4_programmed_input_mA_min_typ_max']],'OCP mA',[round(v,3)for v in r['P14_overcurrent_trip_mA_at_25C_min_typ_max']])
