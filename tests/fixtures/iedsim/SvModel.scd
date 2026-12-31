<?xml version="1.0" encoding="UTF-8"?>
<SCL xmlns="http://www.iec.ch/61850/2003/SCL" version="2007" revision="B" release="4">
  <Header id="Task46Preview"/>
  <Communication>
    <SubNetwork name="Lab" type="8-MMS">
      <ConnectedAP iedName="LAB_IED" apName="AP1">
        <SMV ldInst="LD0" cbName="Primary">
          <Address>
            <P type="MAC-Address">01-0C-CD-04-00-01</P>
            <P type="APPID">4001</P>
            <P type="VLAN-ID">02A</P>
            <P type="VLAN-PRIORITY">4</P>
          </Address>
        </SMV>
        <SMV ldInst="LD0" cbName="Second">
          <Address>
            <P type="MAC-Address">01-0C-CD-04-00-02</P>
            <P type="APPID">4002</P>
          </Address>
        </SMV>
      </ConnectedAP>
    </SubNetwork>
  </Communication>
  <IED name="LAB_IED">
    <AccessPoint name="AP1"><Server><LDevice inst="LD0" ldName="LAB_DOMAIN">
      <LN0 lnClass="LLN0" inst="" lnType="LLN0T">
        <DataSet name="Samples">
          <FCDA ldInst="LD0" lnClass="TCTR" lnInst="1" doName="Amp" daName="instMag.i" fc="MX"/>
          <FCDA ldInst="LD0" lnClass="TCTR" lnInst="1" doName="Amp" daName="q" fc="MX"/>
          <FCDA ldInst="LD0" lnClass="TCTR" lnInst="2" doName="Amp" daName="instMag.i" fc="MX"/>
          <FCDA ldInst="LD0" lnClass="TCTR" lnInst="2" doName="Amp" daName="q" fc="MX"/>
          <FCDA ldInst="LD0" lnClass="TCTR" lnInst="3" doName="Amp" daName="instMag.i" fc="MX"/>
          <FCDA ldInst="LD0" lnClass="TCTR" lnInst="3" doName="Amp" daName="q" fc="MX"/>
          <FCDA ldInst="LD0" lnClass="TVTR" lnInst="1" doName="Vol" daName="instMag.i" fc="MX"/>
          <FCDA ldInst="LD0" lnClass="TVTR" lnInst="1" doName="Vol" daName="q" fc="MX"/>
        </DataSet>
        <SampledValueControl name="Primary" datSet="Samples" smvID="LAB_SV_1" confRev="1" smpMod="SmpPerPeriod" smpRate="80" nofASDU="1" multicast="true">
          <SmvOpts sampleSynchronized="true" refreshTime="false" sampleRate="false" dataSet="false" security="false"/>
        </SampledValueControl>
        <SampledValueControl name="Second" datSet="Samples" smvID="LAB_SV_2" confRev="2" smpMod="SmpPerPeriod" smpRate="80" nofASDU="1" multicast="true">
          <SmvOpts sampleSynchronized="true" refreshTime="false" sampleRate="false" dataSet="false" security="false"/>
        </SampledValueControl>
      </LN0>
      <LN lnClass="TCTR" inst="1" lnType="TCTRT"/>
      <LN lnClass="TCTR" inst="2" lnType="TCTRT"/>
      <LN lnClass="TCTR" inst="3" lnType="TCTRT"/>
      <LN lnClass="TVTR" inst="1" lnType="TVTRT"/>
    </LDevice></Server></AccessPoint>
  </IED>
  <DataTypeTemplates>
    <LNodeType id="LLN0T" lnClass="LLN0"><DO name="Mod" type="ModeT"/></LNodeType>
    <LNodeType id="TCTRT" lnClass="TCTR"><DO name="Amp" type="SavT"/></LNodeType>
    <LNodeType id="TVTRT" lnClass="TVTR"><DO name="Vol" type="SavT"/></LNodeType>
    <DOType id="ModeT" cdc="ENS"><DA name="stVal" fc="ST" bType="Enum" type="ModeEnum"><Val>on</Val></DA></DOType>
    <DOType id="SavT" cdc="SAV">
      <DA name="instMag" fc="MX" bType="Struct" type="IntT"/>
      <DA name="q" fc="MX" bType="Quality"><Val>0</Val></DA>
    </DOType>
    <DAType id="IntT"><BDA name="i" bType="INT32"><Val>0</Val></BDA></DAType>
    <EnumType id="ModeEnum"><EnumVal ord="1">on</EnumVal></EnumType>
  </DataTypeTemplates>
</SCL>
