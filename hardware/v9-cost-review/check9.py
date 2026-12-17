from pathlib import Path
import json,hashlib,itertools,xml.etree.ElementTree as ET
R=Path(__file__).resolve().parent;data={}
targets=[(n,R/n) for n in ['badge','deskpet'] if (R/n/'power-netlist.xml').is_file()]
if not targets:targets=[('board',R)]
for n,d in targets:
 root=ET.parse(d/'power-netlist.xml')
 members={t.get('name'):{x.get('ref')+'.'+x.get('pin')for x in t.findall('node')}for t in root.findall('nets/net')}
 pn={p:k for k,ps in members.items()for p in ps};comps={c.get('ref'):c for c in root.findall('components/comp')}
 def pins(ref,nets):
  for i,s in enumerate(nets.split(),1):
   if s!='-':assert pn[ref+'.'+str(i)]==s,(ref,i,s)
 pins('Q7','RETURN_GATE GND DOCK_RETURN_RAW');pins('R103','DOCK_FUSED RETURN_GATE');pins('R104','RETURN_GATE GND')
 pins('F2','DOCK_RAW DOCK_FUSED');pins('D2','DOCK_FUSED DOCK_RETURN_RAW');pins('Q2','DOCK_G DOCK_REV DOCK_FUSED')
 pins('U3','USB_FUSED GND DOCK_REV GND INPUT_OR_RAW INPUT_OR_RAW INPUT_OR_RAW INPUT_OR_RAW')
 pins('U12','GND INPUT_SS INPUT_ENUV INPUT_OR_RAW CHG_IN - INPUT_ILIM INPUT_OVP')
 pins('U2','PORT_DP GND PORT_DM PORT_DM BRIDGE_3V3 PORT_DP');pins('JP1','PORT_DM SERVICE_DM');pins('JP2','PORT_DP SERVICE_DP')
 pins('U21','BRIDGE_3V3 GND BRIDGE_3V3 TX_PC RX_PC BRIDGE_3V3 SERVICE_DP SERVICE_DM VBUS_SENSE ACT_N - DTR_PC RTS_PC')
 assert pn['U21.0']=='GND'
 assert comps['U24'].findtext('value')=='LM339LVPWR'
 assert members['USB_HOLD']=={'R107.2','U4.6','U24.1','U24.2','U24.13','U24.14'}
 pins('U23','CHG_IN GND CHG_IN - BRIDGE_3V3')
 pins('U24','USB_HOLD USB_HOLD BRIDGE_3V3 CC1 IREF CC2 IREF IREF VBUS_SENSE IREF ACT_N GND USB_HOLD USB_HOLD')
 pins('U25','BRIDGE_3V3 GND TX_PC RX_PC RTS_PC DTR_PC BRIDGE_3V3 BRIDGE_3V3 ACT_N GND BRIDGE_DTR BRIDGE_RTS UART_TX UART_RX VDD_3V17 BRIDGE_3V3')
 pins('R107','EN2 USB_HOLD');pins('R108','BRIDGE_3V3 ACT_N');pins('R105','BRIDGE_3V3 IREF');pins('R106','IREF GND')
 pins('Q5','BRIDGE_GATE BRIDGE_3V3 VBUS_SENSE');pins('R90','VBUS_SENSE GND')
 pins('F1','USB_RAW USB_FUSED')
 pins('U4','- - - - EN2 USB_HOLD - - - VSYS VSYS - CHG_IN')
 pins('R14','CHG_IN EN2');pins('R91','EN2 GND')
 assert members['RETURN_GATE']=={'Q7.1','R103.2','R104.1'} and 'D7' not in comps
 assert not any(x.startswith('J2.') for x in members['GND'])
 for ref,value in [('Q7','AO3400A'),('R103','8.2k 1%'),('R104','10k 1%'),('R17','4.42k 1%')]:assert comps[ref].findtext('value')==value
 for side in 'AB':
  assert pn['J1.'+side+'7']=='PORT_DM' and pn['J1.'+side+'6']=='PORT_DP'
  for p in '49':assert pn['J1.'+side+p]=='USB_RAW'
 assert members['SERVICE_DM']=={'JP1.2','U21.8'} and members['SERVICE_DP']=={'JP2.2','U21.7'}
 lo=9900/(9900+8282);hi=10100/(10100+8118)
 budget=1720/(4420*.99);mos=budget*.048
 data[n]=dict(sha256=hashlib.sha256((d/'work.kicad_sch').read_bytes()).hexdigest(),static_pin_checks='pass',RILIM_A=[1330/(4420*1.01),budget],Vgs_4V75_to_5V50_at_fused=[4.75*lo,5.5*hi],common_ground_reverse_DC_assumes_dock_minus_0V='gate=0, drain=+5 V, body diode reverse biased',Q7_drop_25C_V=mos,Q7_loss_25C_W=mos*budget,remaining_loss_budget_V_at_4V75=4.75-4.5-mos,upper_VGS12_fused_V=12/hi,lower_VGS2p5_fused_V=2.5/lo,release=False)
 rows=[]
 for orientation,j1,j2 in itertools.product('AB',[0,1],[0,1]):
  def reach(sign,j,idx):
   return pn['J1.'+orientation+sign]==pn['JP'+str(j)+'.1'] and [False,True][[j1,j2][j-1]] and pn['JP'+str(j)+'.2']==pn['U21.'+idx]
  both=reach('7',1,'8')and reach('6',2,'7')
  assert both==bool(j1 and j2)
  rows.append([orientation,j1,j2,both])
 assert all(not any(z.startswith('JP') for z in members[g])for g in ['USB_RAW','USB_FUSED','DOCK_FUSED','INPUT_OR_RAW','CHG_IN'])
 data[n].update(jumpers_orientation_jp1_jp2_pair=rows,USB_charge_path_not_through_jumpers=True,CHG_IN_nodes=sorted(members['CHG_IN']))
 print(n,'static continuity passed')
data['limits']={'CC_Vref_nominal_V':3.3*8.2/41.2,'CC_Vref_V_divider_only_at_3.3V':[3.3*8.2*(1+e)/(33*(1-e)+8.2*(1+e))for e in [-.001,.001]],'port_budget_left_if_configured_500mA_and_bridge_25mA_mA':500-25-1000*budget,'measured':False}
data['steady_state_model']=[]
for usb,mag,advertised,act in itertools.product([0,1],repeat=4):
 if not usb and (advertised or act):continue
 state='no supply' if not (usb or mag)else 'ILIM' if advertised or act or not usb else 'standby'
 data['steady_state_model'].append(dict(usb=usb,mag=mag,cc_above_threshold=advertised,ACT_low=act,mode=state))
bounds=data['limits']['CC_Vref_V_divider_only_at_3.3V']
data['limits'].update(U24_Iq_mA_estimate=4*.05,CC_Vref_plus_offset_V_excluding_LDO_error=[bounds[0]-.003,bounds[1]+.003])
(R/('power-review.json' if len(targets)==2 else 'local-recheck.json')).write_text(json.dumps(data,indent=2)+'\n')
