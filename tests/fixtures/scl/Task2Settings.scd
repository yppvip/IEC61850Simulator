<?xml version="1.0" encoding="UTF-8"?>
<SCL xmlns="http://www.iec.ch/61850/2003/SCL" version="2007" revision="B" release="4">
  <Communication>
    <SubNetwork name="Lab" type="8-MMS">
      <ConnectedAP iedName="P2VIEW" apName="AP">
        <Address><P type="IP">127.0.0.1</P></Address>
      </ConnectedAP>
    </SubNetwork>
  </Communication>
  <IED name="P2VIEW">
    <AccessPoint name="AP">
      <Server>
        <LDevice inst="LD0" desc="试验逻辑设备">
          <LN0 lnClass="LLN0" inst="" lnType="Root">
            <DataSet name="Events" desc="试验事件·跳闸 &amp; 告警">
              <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Ind1" daName="stVal" fc="ST"/>
            </DataSet>
          </LN0>
          <LN lnClass="GGIO" inst="1" lnType="Settings" desc="试验逻辑节点">
            <DOI name="Pickup" desc="File pickup title"/>
            <DOI name="Ind1" desc="File indication object">
              <DAI name="q" desc="File quality instance"/>
            </DOI>
          </LN>
        </LDevice>
      </Server>
    </AccessPoint>
  </IED>
  <DataTypeTemplates>
    <LNodeType id="Root" lnClass="LLN0"/>
    <LNodeType id="Settings" lnClass="GGIO">
      <DO name="Pickup" type="PickupType"/>
      <DO name="Mode" type="ModeType"/>
      <DO name="Ind1" type="Indication"/>
    </LNodeType>
    <DOType id="PickupType" cdc="ASG">
      <DA name="setMag" fc="SG" bType="Struct" type="Analogue"/>
      <DA name="units" fc="CF" bType="Struct" type="Unit"/>
      <DA name="minVal" fc="CF" bType="Struct" type="Lower"/>
      <DA name="maxVal" fc="CF" bType="Struct" type="Analogue"/>
    </DOType>
    <DOType id="ModeType" cdc="ENG">
      <DA name="setVal" fc="SP" bType="Enum" type="ModeValues"/>
    </DOType>
    <DOType id="Indication" cdc="SPS">
      <DA name="stVal" fc="ST" bType="BOOLEAN" desc="File indication state"/>
      <DA name="stVal" fc="CF" bType="BOOLEAN" desc="File indication configuration"/>
      <DA name="q" fc="ST" bType="Quality" desc="File quality template"/>
    </DOType>
    <DAType id="Analogue"><BDA name="f" bType="FLOAT32"/></DAType>
    <DAType id="Lower"><BDA name="f" bType="FLOAT32"><Val>0.5</Val></BDA></DAType>
    <DAType id="Unit">
      <BDA name="SIUnit" bType="Enum" type="UnitValues"/>
      <BDA name="multiplier" bType="Enum" type="MultiplierValues"/>
    </DAType>
    <EnumType id="UnitValues"><EnumVal ord="5">A</EnumVal></EnumType>
    <EnumType id="MultiplierValues"><EnumVal ord="0"></EnumVal></EnumType>
    <EnumType id="ModeValues"><EnumVal ord="0">Off</EnumVal><EnumVal ord="1">On</EnumVal></EnumType>
  </DataTypeTemplates>
</SCL>
