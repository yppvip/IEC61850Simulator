<?xml version="1.0" encoding="UTF-8"?>
<!-- Self-authored unit evidence only. Not an XSD or online device sample. -->
<SCL xmlns="http://www.iec.ch/61850/2003/SCL" version="2007" revision="B" release="4">
  <Header id="Task11UnitsSynthetic"/>
  <IED name="UnitIED"><AccessPoint name="AP1"><Server><LDevice inst="LD0">
    <LN0 lnClass="LLN0" inst="" lnType="Zero">
      <DataSet name="LeafDs">
        <FCDA ldInst="LD0" lnClass="MMXU" lnInst="1" doName="PhV.phsA" daName="cVal.mag.f" fc="MX"/>
        <FCDA ldInst="LD0" lnClass="MMXU" lnInst="1" doName="PhV.phsA" daName="cVal.mag.f" fc="MX"/>
        <FCDA ldInst="LD0" lnClass="MMXU" lnInst="1" doName="Array" daName="cVal.mag.f" fc="MX" ix="2"/>
      </DataSet>
      <DataSet name="ObjectDs"><FCDA ldInst="LD0" lnClass="MMXU" lnInst="1" doName="PhV.phsA" fc="MX"/></DataSet>
      <ReportControl name="ReportA" datSet="LeafDs" buffered="true"/>
      <ReportControl name="ReportB" datSet="LeafDs" buffered="false"/>
    </LN0>
    <LN lnClass="MMXU" inst="1" lnType="Measurements">
      <DOI name="PhV"><SDI name="phsA"><SDI name="units">
        <DAI name="SIUnit" valKind="RO" valImport="true"><Val>29</Val></DAI>
        <DAI name="multiplier" valKind="RO" valImport="true"><Val>3</Val></DAI>
      </SDI></SDI></DOI>
      <DOI name="Current"><SDI name="units"><DAI name="SIUnit"><Val>A</Val></DAI><DAI name="multiplier"><Val>m</Val></DAI></SDI></DOI>
      <DOI name="Bad"><SDI name="units"><DAI name="SIUnit"><Val>not-a-unit</Val></DAI></SDI></DOI>
      <DOI name="Dimensionless"><SDI name="units"><DAI name="SIUnit"><Val/></DAI><DAI name="multiplier"><Val/></DAI></SDI></DOI>
      <DOI name="Array" ix="1"><SDI name="units"><DAI name="SIUnit"><Val>V</Val></DAI><DAI name="multiplier"><Val>k</Val></DAI></SDI></DOI>
      <DOI name="Array" ix="2"><SDI name="units"><DAI name="SIUnit"><Val>A</Val></DAI><DAI name="multiplier"><Val/></DAI></SDI></DOI>
    </LN>
  </LDevice></Server></AccessPoint>
  <AccessPoint name="AP2"><Server><LDevice inst="LD1"><LN0 lnClass="LLN0" inst="" lnType="Zero"/><LN lnClass="MMXU" inst="1" lnType="Measurements"/></LDevice></Server></AccessPoint></IED>
  <IED name="OtherIED"><AccessPoint name="AP1"><Server><LDevice inst="LD0"><LN0 lnClass="LLN0" inst="" lnType="Zero"/><LN lnClass="MMXU" inst="1" lnType="Measurements"/></LDevice></Server></AccessPoint></IED>
  <DataTypeTemplates>
    <LNodeType id="Zero" lnClass="LLN0"/>
    <LNodeType id="Measurements" lnClass="MMXU">
      <DO name="PhV" type="Wye"/><DO name="Current" type="Magnitude"/><DO name="NoDataSet" type="Magnitude"/>
      <DO name="Bad" type="Magnitude"/><DO name="Dimensionless" type="Magnitude"/><DO name="Array" type="Phase" count="3"/>
      <DO name="Settings" type="Setting"/><DO name="PhaseNoUnits" type="PhaseNoUnits"/>
    </LNodeType>
    <DOType id="Wye" cdc="WYE"><SDO name="phsA" type="Phase"/><SDO name="phsB" type="Phase"/></DOType>
    <DOType id="Phase" cdc="CMV"><DA name="cVal" fc="MX" bType="Struct" type="Vector"/><DA name="q" fc="MX" bType="Quality"/><DA name="t" fc="MX" bType="Timestamp"/><DA name="units" fc="CF" bType="Struct" type="UnitCfg"/></DOType>
    <DOType id="Magnitude" cdc="MV"><DA name="mag" fc="MX" bType="Struct" type="Analogue"/><DA name="units" fc="CF" bType="Struct" type="UnitCfg"/><DA name="sVC" fc="CF" bType="Struct" type="Scaling"/></DOType>
    <DOType id="Setting" cdc="ASG"><DA name="setMag" fc="SP" bType="Struct" type="Analogue"/><DA name="units" fc="CF" bType="Struct" type="UnitCfg"/></DOType>
    <DOType id="PhaseNoUnits" cdc="CMV"><DA name="cVal" fc="MX" bType="Struct" type="Vector"/></DOType>
    <DAType id="Vector"><BDA name="mag" bType="Struct" type="Analogue"/><BDA name="ang" bType="Struct" type="Analogue"/></DAType>
    <DAType id="Analogue"><BDA name="f" bType="FLOAT32"/><BDA name="i" bType="INT32"/></DAType>
    <DAType id="UnitCfg"><BDA name="SIUnit" bType="Enum" type="UnitNames" valImport="true"><Val>V</Val></BDA><BDA name="multiplier" bType="Enum" type="Prefixes" valImport="true"/></DAType>
    <DAType id="Scaling"><BDA name="scaleFactor" bType="FLOAT32"/><BDA name="offset" bType="FLOAT32"/></DAType>
    <EnumType id="UnitNames"><EnumVal ord="1"/><EnumVal ord="2">m</EnumVal><EnumVal ord="3">kg</EnumVal><EnumVal ord="5">A</EnumVal><EnumVal ord="9">deg</EnumVal><EnumVal ord="29">V</EnumVal><EnumVal ord="33">Hz</EnumVal><EnumVal ord="41">m²</EnumVal><EnumVal ord="83">dBm</EnumVal></EnumType>
    <EnumType id="Prefixes"><EnumVal ord="-6">µ</EnumVal><EnumVal ord="-3">m</EnumVal><EnumVal ord="0"/><EnumVal ord="3">k</EnumVal><EnumVal ord="6">M</EnumVal></EnumType>
  </DataTypeTemplates>
</SCL>
