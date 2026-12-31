<?xml version="1.0" encoding="UTF-8"?>
<SCL xmlns="http://www.iec.ch/61850/2003/SCL" version="2007" revision="B" release="4">
  <Header id="Task47Integrated"/>
  <Communication>
    <SubNetwork name="Lab" type="8-MMS">
      <ConnectedAP iedName="LAB_IED" apName="AP1">
      <GSE ldInst="LD0" cbName="Fast">
        <Address>
          <P type="MAC-Address">01-0C-CD-01-00-01</P>
          <P type="APPID">0042</P>
          <P type="VLAN-ID">02A</P>
          <P type="VLAN-PRIORITY">4</P>
        </Address>
        <MinTime unit="s" multiplier="m">10</MinTime>
        <MaxTime unit="s" multiplier="m">80</MaxTime>
      </GSE>
      <GSE ldInst="LD0" cbName="Slow">
        <Address>
          <P type="MAC-Address">01-0C-CD-01-00-02</P>
          <P type="APPID">0043</P>
        </Address>
        <MinTime unit="s" multiplier="m">20</MinTime>
        <MaxTime unit="s" multiplier="m">160</MaxTime>
      </GSE>
      <GSE ldInst="LD0" cbName="Duplicate">
        <Address>
          <P type="MAC-Address">01-0C-CD-01-00-03</P>
          <P type="APPID">0044</P>
          <P type="VLAN-ID">02A</P>
          <P type="VLAN-PRIORITY">4</P>
        </Address>
        <MinTime unit="s" multiplier="m">10</MinTime>
        <MaxTime unit="s" multiplier="m">100</MaxTime>
      </GSE>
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
        <DataSet name="Events">
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Ind1" daName="stVal" fc="ST"/>
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Set1" daName="setMag.f" fc="SP"/>
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Ind1" daName="q" fc="ST"/>
        </DataSet>
        <DataSet name="Directory">
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Set1" daName="setMag" fc="SP"/>
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Ind1" daName="stVal" fc="ST"/>
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Ind1" daName="stVal" fc="ST"/>
        </DataSet>
        <DataSet name="Feedback">
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Ind1" daName="stVal" fc="ST"/>
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Ind1" daName="t" fc="ST"/>
        </DataSet>
        <DataSet name="Repeated">
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Ind1" daName="stVal" fc="ST"/>
          <FCDA ldInst="LD0" lnClass="GGIO" lnInst="1" doName="Ind1" daName="stVal" fc="ST"/>
        </DataSet>
        <GSEControl name="Fast" type="GOOSE" appID="LAB_FAST" datSet="Events" confRev="7"/>
        <GSEControl name="Slow" type="GOOSE" appID="LAB_SLOW" datSet="Feedback" confRev="2"/>
        <GSEControl name="Duplicate" type="GOOSE" appID="LAB_DUP" datSet="Repeated" confRev="1"/>
        <ReportControl name="Events" rptID="LAB_EVENTS" datSet="Events" buffered="false" indexed="true" confRev="1" bufTime="0" intgPd="0">
          <TrgOps dchg="true" qchg="true" gi="true"/>
          <OptFields seqNum="true" reasonCode="true" dataSet="true" configRef="true"/>
          <RptEnabled max="1"/>
        </ReportControl>
        <ReportControl name="Disabled" rptID="LAB_DISABLED" datSet="Events" buffered="false" indexed="true" confRev="1" bufTime="0" intgPd="0">
          <TrgOps dchg="true" qchg="true" gi="true"/>
          <OptFields seqNum="true" reasonCode="true" dataSet="true" configRef="true"/>
          <RptEnabled max="1"/>
        </ReportControl>
        <ReportControl name="Buffered" rptID="LAB_BUFFERED" datSet="Events" buffered="true" indexed="true" confRev="1" bufTime="0" intgPd="0">
          <TrgOps dchg="true" qchg="true" gi="true"/>
          <OptFields seqNum="true" reasonCode="true" dataSet="true" configRef="true" entryID="true" bufOvfl="true"/>
          <RptEnabled max="1"/>
        </ReportControl>
        <ReportControl name="Updates" rptID="LAB_UPDATES" datSet="Events" buffered="false" indexed="true" confRev="1" bufTime="0" intgPd="300">
          <TrgOps dupd="true" period="true" gi="true"/>
          <OptFields seqNum="true" reasonCode="true" dataSet="true" configRef="true"/>
          <RptEnabled max="1"/>
        </ReportControl>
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
      <LN lnClass="GGIO" inst="1" lnType="GGIOT"/>
      <LN lnClass="TCTR" inst="1" lnType="TCTRT"/>
      <LN lnClass="TCTR" inst="2" lnType="TCTRT"/>
      <LN lnClass="TCTR" inst="3" lnType="TCTRT"/>
      <LN lnClass="TVTR" inst="1" lnType="TVTRT"/>
    </LDevice></Server></AccessPoint>
  </IED>
  <DataTypeTemplates>
    <LNodeType id="LLN0T" lnClass="LLN0"><DO name="Mod" type="ModeT"/></LNodeType>
    <LNodeType id="GGIOT" lnClass="GGIO">
      <DO name="Ind1" type="SpsT"/>
      <DO name="Set1" type="AsgT"/>
      <DO name="Set2" type="AsgT"/>
      <DO name="Ctl1" type="DirectT"/>
      <DO name="Ctl2" type="SboT"/>
    </LNodeType>
    <LNodeType id="TCTRT" lnClass="TCTR"><DO name="Amp" type="SavT"/></LNodeType>
    <LNodeType id="TVTRT" lnClass="TVTR"><DO name="Vol" type="SavT"/></LNodeType>
    <DOType id="SavT" cdc="SAV">
      <DA name="instMag" fc="MX" bType="Struct" type="IntT"/>
      <DA name="q" fc="MX" bType="Quality"><Val>0</Val></DA>
    </DOType>
    <DAType id="IntT"><BDA name="i" bType="INT32"><Val>0</Val></BDA></DAType>
    <DOType id="ModeT" cdc="ENS"><DA name="stVal" fc="ST" bType="Enum" type="ModeEnum"><Val>on</Val></DA></DOType>
    <DOType id="SpsT" cdc="SPS">
      <DA name="stVal" fc="ST" bType="BOOLEAN" dchg="true"><Val>false</Val></DA>
      <DA name="q" fc="ST" bType="Quality" qchg="true"><Val>0</Val></DA>
      <DA name="t" fc="ST" bType="Timestamp"><Val>2026-12-17T08:00:00Z</Val></DA>
      <DA name="label" fc="DC" bType="VisString32"><Val>LAB</Val></DA>
    </DOType>
    <DOType id="AsgT" cdc="ASG">
      <DA name="setMag" fc="SP" bType="Struct" type="AnalogT" dchg="true" dupd="true"/>
      <DA name="counter" fc="SP" bType="INT32"><Val>-42</Val></DA>
      <DA name="enabled" fc="SP" bType="BOOLEAN"><Val>false</Val></DA>
      <DA name="precise" fc="SP" bType="FLOAT64"><Val>1.25</Val></DA>
      <DA name="unsigned" fc="SP" bType="INT32U"><Val>4294967295</Val></DA>
      <DA name="longVal" fc="SP" bType="INT64"><Val>-9223372036854775808</Val></DA>
      <DA name="small" fc="SP" bType="INT8"><Val>-128</Val></DA>
      <DA name="mode" fc="SP" bType="Enum" type="ModeEnum"><Val>on</Val></DA>
    </DOType>
    <DAType id="AnalogT"><BDA name="f" bType="FLOAT32"><Val>1.5</Val></BDA></DAType>
    <EnumType id="ModeEnum"><EnumVal ord="1">on</EnumVal><EnumVal ord="2">blocked</EnumVal></EnumType>
    <DOType id="DirectT" cdc="SPC">
      <DA name="stVal" fc="ST" bType="BOOLEAN"><Val>false</Val></DA>
      <DA name="ctlModel" fc="CF" bType="Enum" type="CtlModel"><Val>direct</Val></DA>
      <DA name="Oper" fc="CO" bType="Struct" type="OperateT"/>
    </DOType>
    <DOType id="SboT" cdc="SPC">
      <DA name="stVal" fc="ST" bType="BOOLEAN"><Val>false</Val></DA>
      <DA name="ctlModel" fc="CF" bType="Enum" type="CtlModel"><Val>sbo</Val></DA>
      <DA name="sboTimeout" fc="CF" bType="INT32U"><Val>500</Val></DA>
      <DA name="SBO" fc="CO" bType="VisString129"/>
      <DA name="Oper" fc="CO" bType="Struct" type="OperateT"/>
      <DA name="Cancel" fc="CO" bType="Struct" type="CancelT"/>
    </DOType>
    <DAType id="OperateT">
      <BDA name="ctlVal" bType="BOOLEAN"/><BDA name="origin" bType="Struct" type="OriginT"/>
      <BDA name="ctlNum" bType="INT8U"/><BDA name="T" bType="Timestamp"/>
      <BDA name="Test" bType="BOOLEAN"/><BDA name="Check" bType="Check"/>
    </DAType>
    <DAType id="CancelT">
      <BDA name="ctlVal" bType="BOOLEAN"/><BDA name="origin" bType="Struct" type="OriginT"/>
      <BDA name="ctlNum" bType="INT8U"/><BDA name="T" bType="Timestamp"/><BDA name="Test" bType="BOOLEAN"/>
    </DAType>
    <DAType id="OriginT"><BDA name="orCat" bType="Enum" type="OriginCat"/><BDA name="orIdent" bType="Octet64"/></DAType>
    <EnumType id="OriginCat"><EnumVal ord="0">not-supported</EnumVal><EnumVal ord="3">station-control</EnumVal></EnumType>
    <EnumType id="CtlModel"><EnumVal ord="1">direct</EnumVal><EnumVal ord="2">sbo</EnumVal></EnumType>
  </DataTypeTemplates>
</SCL>
