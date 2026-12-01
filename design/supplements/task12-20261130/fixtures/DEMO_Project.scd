<?xml version="1.0" encoding="UTF-8"?>
<SCL xmlns="http://www.iec.ch/61850/2003/SCL" version="2007" revision="B" release="4">
  <Header id="TASK12_DESIGN_DEMO"/>
  <!-- Self-built design fixture; no real project data; full XSD validation not run. -->
  <IED name="DEMO_IED_A">
    <AccessPoint name="AP1">
      <Server>
        <LDevice inst="LD0">
          <LN0 lnClass="LLN0" inst="" lnType="DEMO_LLN0">
            <DataSet name="dsMeasBay_01">
              <FCDA ldInst="LD0" lnClass="MMXU" lnInst="1" doName="TotW" daName="mag.f" fc="MX"/>
            </DataSet>
            <ReportControl name="brcbMeas_01" datSet="dsMeasBay_01" buffered="true" confRev="1"/>
          </LN0>
          <LN lnClass="MMXU" inst="1" lnType="DEMO_MMXU" desc="用于演示长文本换行的三相总有功功率测量说明，来源为自建脱敏模型，文件声明不代表设备在线采集结果。"/>
        </LDevice>
        <LDevice inst="MEASUREMENT_BAY_LONG_NAME_LD0">
          <LN0 lnClass="LLN0" inst="" lnType="DEMO_LLN0"/>
          <LN lnClass="MMXU" inst="1" lnType="DEMO_MMXU"/>
        </LDevice>
      </Server>
    </AccessPoint>
  </IED>
  <DataTypeTemplates>
    <LNodeType id="DEMO_LLN0" lnClass="LLN0"/>
    <LNodeType id="DEMO_MMXU" lnClass="MMXU"><DO name="TotW" type="DEMO_MV"/></LNodeType>
    <DOType id="DEMO_MV" cdc="MV">
      <DA name="mag" bType="Struct" type="DEMO_ANALOG" fc="MX"/>
      <DA name="units" bType="Struct" type="DEMO_UNIT" fc="CF"/>
    </DOType>
    <DAType id="DEMO_ANALOG">
      <BDA name="f" bType="FLOAT32"/>
    </DAType>
    <DAType id="DEMO_UNIT">
      <BDA name="SIUnit" bType="Enum" type="DEMO_SIUnit"><Val>W</Val></BDA>
      <BDA name="multiplier" bType="Enum" type="DEMO_Multiplier"><Val>k</Val></BDA>
    </DAType>
    <EnumType id="DEMO_SIUnit"><EnumVal ord="38">W</EnumVal></EnumType>
    <EnumType id="DEMO_Multiplier"><EnumVal ord="3">k</EnumVal><EnumVal ord="6">M</EnumVal></EnumType>
  </DataTypeTemplates>
</SCL>
