<?xml version="1.0" encoding="UTF-8"?>
<SCL xmlns="http://www.iec.ch/61850/2003/SCL" version="2007" revision="B" release="4">
  <Header id="Task41Fixture"/>
  <IED name="LAB_OTHER">
    <AccessPoint name="AP1"><Server><LDevice inst="LD0">
      <LN0 lnClass="LLN0" inst="" lnType="LLN0T"/>
    </LDevice></Server></AccessPoint>
  </IED>
  <IED name="LAB_IED">
    <AccessPoint name="AP1"><Server><LDevice inst="LD1">
      <LN0 lnClass="LLN0" inst="" lnType="LLN0T"/>
    </LDevice></Server></AccessPoint>
    <AccessPoint name="AP2"><Server><LDevice inst="LD0" ldName="LAB_DOMAIN">
      <LN0 lnClass="LLN0" inst="" lnType="LLN0T">
        <DataSet name="Events">
          <FCDA ldInst="LD0" prefix="A" lnClass="GGIO" lnInst="1" doName="Ind1" daName="stVal" fc="ST"/>
          <FCDA ldInst="LD0" prefix="A" lnClass="GGIO" lnInst="1" doName="Set1" daName="setMag" fc="SP"/>
          <FCDA ldInst="LD0" prefix="A" lnClass="GGIO" lnInst="1" doName="Ind1" daName="stVal" fc="ST"/>
          <FCDA ldInst="LD0" prefix="A" lnClass="GGIO" lnInst="1" doName="Array1" daName="sample" fc="MX" ix="1"/>
        </DataSet>
        <ReportControl name="Events" rptID="LAB_EVENTS" datSet="Events" buffered="false" indexed="true" confRev="1" bufTime="0" intgPd="0">
          <TrgOps dchg="true" qchg="true" gi="true"/>
          <OptFields seqNum="true" reasonCode="true" dataSet="true" configRef="true"/>
          <RptEnabled max="1"/>
        </ReportControl>
        <GSEControl name="EventGo" datSet="Events" confRev="1" appID="LAB_GOOSE"/>
        <SampledValueControl name="EventSv" datSet="Events" confRev="1" smvID="LAB_SV"/>
      </LN0>
      <LN prefix="A" lnClass="GGIO" inst="1" lnType="GGIOT">
        <DOI name="Ind1"><DAI name="stVal" desc="Indication instance"><Val>0</Val></DAI></DOI>
        <DOI name="Set1"><SDI name="setMag"><DAI name="f"><Val>2</Val></DAI></SDI></DOI>
        <DOI name="Array1"><SDI name="sample" ix="1"><DAI name="i"><Val>18</Val></DAI></SDI></DOI>
      </LN>
    </LDevice></Server></AccessPoint>
    <AccessPoint name="Mirror"><ServerAt apName="AP2"/></AccessPoint>
  </IED>
  <DataTypeTemplates>
    <LNodeType id="LLN0T" lnClass="LLN0"><DO name="Mod" type="ModeT"/></LNodeType>
    <LNodeType id="GGIOT" lnClass="GGIO">
      <DO name="Ind1" type="SpsT" desc="Indication template"/>
      <DO name="Set1" type="AsgT"/>
      <DO name="Array1" type="ArrayT"/>
    </LNodeType>
    <DOType id="ModeT" cdc="ENS"><DA name="stVal" fc="ST" bType="Enum" type="ModeEnum"><Val>on</Val></DA></DOType>
    <DOType id="SpsT" cdc="SPS">
      <DA name="stVal" fc="ST" bType="BOOLEAN" dchg="true"><Val>true</Val></DA>
      <DA name="q" fc="ST" bType="Quality" qchg="true"/>
      <DA name="t" fc="ST" bType="Timestamp"/>
      <DA name="note" fc="DC" bType="VisString32"><Val/></DA>
    </DOType>
    <DOType id="AsgT" cdc="ASG">
      <DA name="setMag" fc="SP" bType="Struct" type="AnalogT" dchg="true"/>
      <DA name="counter" fc="SP" bType="INT64"><Val>-9223372036854775808</Val></DA>
      <DA name="wide" fc="SP" bType="INT64U"><Val>18446744073709551615</Val></DA>
    </DOType>
    <DOType id="ArrayT" cdc="MV"><DA name="sample" fc="MX" bType="Struct" type="ArrayEntryT" count="3"/></DOType>
    <DAType id="AnalogT"><BDA name="f" bType="FLOAT32"><Val>1.5</Val></BDA></DAType>
    <DAType id="ArrayEntryT"><BDA name="i" bType="INT24"><Val>5</Val></BDA></DAType>
    <EnumType id="ModeEnum"><EnumVal ord="1">on</EnumVal><EnumVal ord="2">blocked</EnumVal></EnumType>
  </DataTypeTemplates>
</SCL>
