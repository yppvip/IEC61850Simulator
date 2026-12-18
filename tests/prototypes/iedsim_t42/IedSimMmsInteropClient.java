import com.beanit.iec61850bean.*;
import java.io.IOException;
import java.net.InetAddress;
import java.time.Instant;
import java.util.Arrays;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.function.Predicate;

public final class IedSimMmsInteropClient implements ClientEventListener {
    private static final String DOMAIN = "LAB_DOMAIN";
    private static final String STATUS = DOMAIN + "/GGIO1.Ind1.stVal";
    private static final String QUALITY = DOMAIN + "/GGIO1.Ind1.q";
    private static final String SETPOINT = DOMAIN + "/GGIO1.Set1.setMag.f";
    private static final String DENIED = DOMAIN + "/GGIO1.Set2.setMag.f";
    private static final String DATASET = DOMAIN + "/LLN0.Events";
    private static final String RCB = DOMAIN + "/LLN0.Events01";
    private final ArrayBlockingQueue<Report> reports = new ArrayBlockingQueue<>(8);
    private final CountDownLatch closed = new CountDownLatch(1);

    public static void main(String[] args) throws Exception {
        new IedSimMmsInteropClient().run(Integer.parseInt(args[0]));
    }

    @Override public void newReport(Report report) {
        require(reports.offer(report), "report overflow");
    }
    @Override public void associationClosed(IOException error) { closed.countDown(); }

    private void run(int port) throws Exception {
        ClientSap sap = new ClientSap();
        sap.setResponseTimeout(1500);
        sap.setMessageFragmentTimeout(1500);
        InetAddress loopback = InetAddress.getByName("127.0.0.1");
        ClientAssociation association = sap.associate(loopback, port, null, this);
        try {
            ServerModel model = association.retrieveModel();
            BdaBoolean status = (BdaBoolean)model.findModelNode(STATUS, Fc.ST);
            BdaQuality quality = (BdaQuality)model.findModelNode(QUALITY, Fc.ST);
            BdaTimestamp timestamp = (BdaTimestamp)model.findModelNode(DOMAIN + "/GGIO1.Ind1.t", Fc.ST);
            BdaFloat32 setpoint = (BdaFloat32)model.findModelNode(SETPOINT, Fc.SP);
            BdaFloat32 denied = (BdaFloat32)model.findModelNode(DENIED, Fc.SP);
            BdaInt32 counter = (BdaInt32)model.findModelNode(DOMAIN + "/GGIO1.Set1.counter", Fc.SP);
            BdaBoolean enabled = (BdaBoolean)model.findModelNode(DOMAIN + "/GGIO1.Set1.enabled", Fc.SP);
            BdaFloat64 precise = (BdaFloat64)model.findModelNode(DOMAIN + "/GGIO1.Set1.precise", Fc.SP);
            BdaInt32U unsigned = (BdaInt32U)model.findModelNode(DOMAIN + "/GGIO1.Set1.unsigned", Fc.SP);
            BdaInt64 longVal = (BdaInt64)model.findModelNode(DOMAIN + "/GGIO1.Set1.longVal", Fc.SP);
            BdaInt8 small = (BdaInt8)model.findModelNode(DOMAIN + "/GGIO1.Set1.small", Fc.SP);
            BdaInt8 mode = (BdaInt8)model.findModelNode(DOMAIN + "/GGIO1.Set1.mode", Fc.SP);
            BdaVisibleString label = (BdaVisibleString)model.findModelNode(DOMAIN + "/GGIO1.Ind1.label", Fc.DC);
            DataSet dataset = model.getDataSet(DATASET);
            DataSet directory = model.getDataSet(DOMAIN + "/LLN0.Directory");
            Urcb rcb = model.getUrcb(RCB);
            Urcb disabled = model.getUrcb(DOMAIN + "/LLN0.Disabled01");
            require(status != null && quality != null && setpoint != null && denied != null &&
                counter != null && label != null && rcb != null && disabled != null, "typed directory");
            require(dataset != null && !dataset.isDeletable() && dataset.getMembers().size() == 3, "static dataset");
            require(matches(dataset.getMember(0), STATUS, Fc.ST) && matches(dataset.getMember(1), SETPOINT, Fc.SP) &&
                matches(dataset.getMember(2), QUALITY, Fc.ST), "dataset order");
            require(directory != null && !directory.isDeletable() && directory.getMembers().size() == 3 &&
                matches(directory.getMember(0), DOMAIN + "/GGIO1.Set1.setMag", Fc.SP) &&
                matches(directory.getMember(1), STATUS, Fc.ST) && matches(directory.getMember(2), STATUS, Fc.ST),
                "structured and repeated members");
            association.getDataSetValues(directory);
            association.getDataValues(counter);
            association.getDataValues(label);
            require(counter.getValue() == -42 && "LAB".equals(label.getStringValue()),
                "typed values counter=" + counter.getValue() + " label=" + label.getStringValue());
            association.getDataValues(unsigned);
            association.getDataValues(longVal);
            association.getDataValues(small);
            association.getDataValues(mode);
            association.getDataValues(precise);
            read(association, enabled, false);
            require(unsigned.getValue() == 4294967295L && longVal.getValue() == Long.MIN_VALUE &&
                small.getValue() == -128 && mode.getValue() == 1 && precise.getDouble() == 1.25, "typed extrema");
            read(association, status, false);
            read(association, quality, BdaQuality.Validity.GOOD);
            association.getDataValues(timestamp);
            require(timestamp.getInstant().equals(Instant.parse("2026-12-17T08:00:00Z")) &&
                timestamp.getClockNotSynchronized(), "initial timestamp and clock quality");
            read(association, setpoint, 1.5f);
            read(association, denied, 1.5f);
            BdaBoolean missing = new BdaBoolean(new ObjectReference(DOMAIN + "/GGIO1.Ind1.missing"), Fc.ST, null, false, false);
            try {
                association.getDataValues(missing);
                throw new AssertionError("missing field read accepted");
            } catch (ServiceError expected) {
                require(expected.getErrorCode() != ServiceError.FAILED_DUE_TO_COMMUNICATIONS_CONSTRAINT, "missing field read error");
                System.out.println("DENIED missing read code=" + expected.getErrorCode());
            }
            System.out.println("READ typed directory and two static datasets");

            association.getRcbValues(rcb);
            require(!rcb.getRptEna().getValue() && rcb.getConfRev().getValue() == 1L, "initial RCB");
            require(rcb.getTrgOps().isDataChange() && rcb.getTrgOps().isQualityChange() &&
                rcb.getTrgOps().isGeneralInterrogation(), "trigger flags");
            try {
                association.enableReporting(disabled);
                throw new AssertionError("disabled RCB enabled");
            } catch (ServiceError expected) {
                require(expected.getErrorCode() == ServiceError.ACCESS_VIOLATION, "disabled RCB error");
                System.out.println("DENIED disabled RCB");
            }
            rcb.getBufTm().setValue(12L);
            reject(association, rcb.getBufTm(), "RCB parameter");
            association.getRcbValues(rcb);
            require(rcb.getBufTm().getValue() == 0L, "RCB unchanged");
            association.reserveUrcb(rcb);
            association.enableReporting(rcb);

            denied.setFloat(42.0f);
            reject(association, denied, "unlisted SP");
            status.setValue(true);
            reject(association, status, "ST");
            label.setValue("CHANGED".getBytes("US-ASCII"));
            reject(association, label, "DC");
            FcModelNode structured = (FcModelNode)model.findModelNode(DOMAIN + "/GGIO1.Set1.setMag", Fc.SP);
            setpoint.setFloat(44.0f);
            reject(association, structured, "structured write");
            BdaBoolean wrongType = new BdaBoolean(new ObjectReference(SETPOINT), Fc.SP, null, false, false);
            wrongType.setValue(true);
            reject(association, wrongType, "wrong type");
            setpoint.setFloat(Float.NaN);
            reject(association, setpoint, "nonfinite");
            read(association, setpoint, 1.5f);
            read(association, denied, 1.5f);
            read(association, status, false);
            quiet("rejected writes");

            setpoint.setFloat(2.5f);
            association.setDataValues(setpoint);
            read(association, setpoint, 2.5f);
            Report dchg = report("dchg", new boolean[]{false, true, false}, BdaReasonForInclusion::isDataChange);
            require(((BdaFloat32)dchg.getValues().get(0)).getFloat() == 2.5f, "reported setpoint");
            association.setDataValues(setpoint);
            quiet("same value");
            signal("FORCE", 'f');
            setpoint.setFloat(3.0f);
            reject(association, setpoint, "forced field");
            read(association, setpoint, 2.5f);
            signal("UNFORCE", 'u');
            signal("UPDATE_QUALITY", 'q');
            Report qchg = report("qchg", new boolean[]{false, false, true}, BdaReasonForInclusion::isQualityChange);
            require(((BdaQuality)qchg.getValues().get(0)).getValidity() == BdaQuality.Validity.INVALID, "quality change");
            association.getDataValues(timestamp);
            require(timestamp.getInstant().equals(Instant.parse("2026-12-17T08:00:01Z")) &&
                timestamp.getClockNotSynchronized(), "batch timestamp readback");
            association.startGi(rcb);
            Report gi = report("GI", new boolean[]{true, true, true}, BdaReasonForInclusion::isGeneralInterrogation);
            require(matches(gi.getValues().get(0), STATUS, Fc.ST) &&
                matches(gi.getValues().get(1), SETPOINT, Fc.SP) && matches(gi.getValues().get(2), QUALITY, Fc.ST), "GI order");
            require(!((BdaBoolean)gi.getValues().get(0)).getValue() &&
                ((BdaFloat32)gi.getValues().get(1)).getFloat() == 2.5f &&
                ((BdaQuality)gi.getValues().get(2)).getValidity() == BdaQuality.Validity.INVALID, "GI values");
            require(qchg.getSqNum() == dchg.getSqNum() + 1 && gi.getSqNum() == qchg.getSqNum() + 1, "sequences");
            association.disableReporting(rcb);
            association.cancelUrcbReservation(rcb);
            setpoint.setFloat(3.5f);
            association.setDataValues(setpoint);
            read(association, setpoint, 3.5f);
            quiet("disabled report");
            counter.setValue(-43);
            association.setDataValues(counter);
            enabled.setValue(true);
            association.setDataValues(enabled);
            precise.setDouble(2.25);
            association.setDataValues(precise);
            unsigned.setValue(4294967294L);
            association.setDataValues(unsigned);
            longVal.setValue(Long.MIN_VALUE + 1);
            association.setDataValues(longVal);
            small.setValue((byte)-127);
            association.setDataValues(small);
            mode.setValue((byte)2);
            association.setDataValues(mode);
            BdaInt64 overflow = new BdaInt64(counter.getReference(), Fc.SP, null, false, false);
            overflow.setValue(2147483648L);
            reject(association, overflow, "integer overflow");
            mode.setValue((byte)3);
            reject(association, mode, "unknown enum");
            association.getDataValues(counter);
            association.getDataValues(precise);
            association.getDataValues(unsigned);
            association.getDataValues(longVal);
            association.getDataValues(small);
            association.getDataValues(mode);
            read(association, enabled, true);
            require(counter.getValue() == -43 && precise.getDouble() == 2.25 && unsigned.getValue() == 4294967294L &&
                longVal.getValue() == Long.MIN_VALUE + 1 && small.getValue() == -127 && mode.getValue() == 2,
                "typed write readback");
            System.out.println("WRITE boolean float64 integer enum and overflow checks");
            int accepted = 0, rejected = 0;
            long burstStart = System.nanoTime();
            for (int i = 0; i < 240; ++i) {
                try {
                    association.setDataValues(setpoint);
                    ++accepted;
                } catch (ServiceError error) {
                    require(error.getErrorCode() != ServiceError.FAILED_DUE_TO_COMMUNICATIONS_CONSTRAINT, "burst communication");
                    ++rejected;
                }
            }
            require(accepted > 0, "burst completed");
            read(association, setpoint, 3.5f);
            System.out.println("BURST accepted=" + accepted + " rejected=" + rejected +
                " elapsedMs=" + TimeUnit.NANOSECONDS.toMillis(System.nanoTime() - burstStart));
            try {
                ClientAssociation second = sap.associate(loopback, port, null, null);
                second.close();
                throw new AssertionError("second association admitted");
            } catch (IOException expected) {
                System.out.println("CAPACITY second rejected");
            }
            read(association, status, false);
            association.close();
        } finally {
            association.close();
        }

        Thread.sleep(150);
        IedSimMmsInteropClient next = new IedSimMmsInteropClient();
        association = sap.associate(loopback, port, null, next);
        try {
            ServerModel reopened = association.retrieveModel();
            Urcb rcb = reopened.getUrcb(RCB);
            association.getRcbValues(rcb);
            require(!rcb.getRptEna().getValue(), "RCB disabled on reconnect");
            read(association, (BdaFloat32)reopened.findModelNode(SETPOINT, Fc.SP), 3.5f);
            association.reserveUrcb(rcb);
            association.enableReporting(rcb);
            association.startGi(rcb);
            next.report("reconnect GI", new boolean[]{true, true, true}, BdaReasonForInclusion::isGeneralInterrogation);
            System.out.println("STOP_WITH_ASSOCIATION");
            require(next.closed.await(4, TimeUnit.SECONDS), "active association closed");
            System.out.println("ASSOCIATION_CLOSED");
        } finally {
            association.close();
        }
    }

    private static void signal(String label, int expected) throws IOException {
        System.out.println(label);
        require(System.in.read() == expected, "host synchronization: " + label);
    }
    private static boolean matches(FcModelNode node, String ref, Fc fc) {
        return ref.equals(node.getReference().toString()) && node.getFc() == fc;
    }
    private static void read(ClientAssociation connection, FcModelNode node, Object expected) throws Exception {
        connection.getDataValues(node);
        Object value = node instanceof BdaFloat32 ? ((BdaFloat32)node).getFloat() :
            node instanceof BdaQuality ? ((BdaQuality)node).getValidity() : ((BdaBoolean)node).getValue();
        require(expected.equals(value), "readback " + node.getReference() + " actual=" + value);
    }
    private static void reject(ClientAssociation connection, FcModelNode node, String label) throws Exception {
        try {
            connection.setDataValues(node);
        } catch (ServiceError error) {
            require(error.getErrorCode() != ServiceError.FAILED_DUE_TO_COMMUNICATIONS_CONSTRAINT,
                "service rejection: " + label);
            System.out.println("DENIED " + label + " code=" + error.getErrorCode());
            return;
        }
        throw new AssertionError("write accepted: " + label);
    }
    private void quiet(String label) throws InterruptedException {
        require(reports.poll(250, TimeUnit.MILLISECONDS) == null, "unexpected report: " + label);
        System.out.println("QUIET " + label + " 250ms");
    }
    private Report report(String label, boolean[] mask, Predicate<BdaReasonForInclusion> reason) throws InterruptedException {
        Report report = reports.poll(2, TimeUnit.SECONDS);
        require(report != null, "missing report: " + label);
        require("LAB_EVENTS".equals(report.getRptId()) && DATASET.equals(report.getDataSetRef()) &&
            Long.valueOf(1).equals(report.getConfRev()), "report identity: " + label);
        require(Arrays.equals(mask, report.getInclusionBitString()), "inclusion: " + label);
        require(report.getReasonCodes().size() == report.getValues().size() &&
            report.getReasonCodes().stream().allMatch(reason), "reason: " + label);
        System.out.println("REPORT " + label + " sq=" + report.getSqNum() + " mask=" + Arrays.toString(mask));
        return report;
    }
    private static void require(boolean condition, String check) {
        if (!condition) throw new AssertionError(check);
    }
}
