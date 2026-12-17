import com.beanit.iec61850bean.BdaBoolean;
import com.beanit.iec61850bean.BdaFloat32;
import com.beanit.iec61850bean.BdaQuality;
import com.beanit.iec61850bean.BdaReasonForInclusion;
import com.beanit.iec61850bean.ClientAssociation;
import com.beanit.iec61850bean.ClientEventListener;
import com.beanit.iec61850bean.ClientSap;
import com.beanit.iec61850bean.DataSet;
import com.beanit.iec61850bean.Fc;
import com.beanit.iec61850bean.FcModelNode;
import com.beanit.iec61850bean.ObjectReference;
import com.beanit.iec61850bean.Report;
import com.beanit.iec61850bean.ServerModel;
import com.beanit.iec61850bean.ServiceError;
import com.beanit.iec61850bean.Urcb;
import java.io.IOException;
import java.net.InetAddress;
import java.util.Arrays;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.function.Predicate;

public final class IedSimProbeClient implements ClientEventListener {
    private static final String DOMAIN = "LAB_IEDLD0";
    private static final String STATUS = DOMAIN + "/GGIO1.Ind1.stVal";
    private static final String QUALITY = DOMAIN + "/GGIO1.Ind1.q";
    private static final String SETPOINT = DOMAIN + "/GGIO1.Set1.setMag.f";
    private static final String DENIED = DOMAIN + "/GGIO1.Set2.setMag.f";
    private static final String DATASET = DOMAIN + "/LLN0.Events";
    private static final String RCB = DOMAIN + "/LLN0.Events01";

    private final ArrayBlockingQueue<Report> reports = new ArrayBlockingQueue<>(8);
    private final CountDownLatch closed = new CountDownLatch(1);

    public static void main(String[] args) throws Exception {
        new IedSimProbeClient().run(Integer.parseInt(args[0]));
    }

    @Override
    public void newReport(Report report) {
        require(reports.offer(report), "report queue overflow");
    }

    @Override
    public void associationClosed(IOException error) {
        closed.countDown();
    }

    private void run(int port) throws Exception {
        ClientSap sap = new ClientSap();
        sap.setResponseTimeout(1500);
        sap.setMessageFragmentTimeout(1500);
        InetAddress loopback = InetAddress.getByName("127.0.0.1");
        ClientAssociation connection = sap.associate(loopback, port, null, this);
        try {
            ServerModel model = connection.retrieveModel();
            BdaBoolean status = (BdaBoolean) model.findModelNode(STATUS, Fc.ST);
            BdaQuality quality = (BdaQuality) model.findModelNode(QUALITY, Fc.ST);
            BdaFloat32 setpoint = (BdaFloat32) model.findModelNode(SETPOINT, Fc.SP);
            BdaFloat32 denied = (BdaFloat32) model.findModelNode(DENIED, Fc.SP);
            DataSet dataset = model.getDataSet(DATASET);
            Urcb rcb = model.getUrcb(RCB);
            require(status != null && quality != null && setpoint != null && denied != null &&
                rcb != null && dataset != null, "typed directory");
            require(!dataset.isDeletable() && dataset.getMembers().size() == 3, "static data set");
            require(matches(dataset.getMember(0), STATUS, Fc.ST) &&
                matches(dataset.getMember(1), SETPOINT, Fc.SP) &&
                matches(dataset.getMember(2), QUALITY, Fc.ST), "member ordering and FC");
            readExpected(connection, status, false);
            readExpected(connection, quality, BdaQuality.Validity.GOOD);
            readExpected(connection, setpoint, 1.5f);
            readExpected(connection, denied, 9.0f);
            System.out.println("READ typed fields=4 data-set members=3 in declared order");

            connection.getRcbValues(rcb);
            require(!rcb.getRptEna().getValue() && rcb.getConfRev().getValue() == 1L, "initial RCB");
            require(rcb.getTrgOps().isDataChange() && rcb.getTrgOps().isQualityChange() &&
                rcb.getTrgOps().isGeneralInterrogation(), "URCB trigger options");
            connection.reserveUrcb(rcb);
            connection.enableReporting(rcb);

            denied.setFloat(11.0f);
            expectDenied(connection, denied, ServiceError.ACCESS_VIOLATION, "unlisted SP");
            status.setValue(true);
            expectDenied(connection, status, ServiceError.ACCESS_VIOLATION, "ST");
            BdaBoolean wrongType = new BdaBoolean(new ObjectReference(SETPOINT), Fc.SP, null, false, false);
            wrongType.setValue(true);
            expectDenied(connection, wrongType, ServiceError.TYPE_CONFLICT, "wrong type");
            setpoint.setFloat(101.0f);
            expectDenied(connection, setpoint, ServiceError.PARAMETER_VALUE_INCONSISTENT, "value range");
            readExpected(connection, setpoint, 1.5f);
            readExpected(connection, denied, 9.0f);
            readExpected(connection, status, false);
            expectQuiet("rejected writes");

            setpoint.setFloat(2.5f);
            connection.setDataValues(setpoint);
            readExpected(connection, setpoint, 2.5f);
            Report changed = expectReport("dchg", new boolean[]{false, true, false},
                BdaReasonForInclusion::isDataChange);
            require(((BdaFloat32) changed.getValues().get(0)).getFloat() == 2.5f, "reported setpoint");
            connection.setDataValues(setpoint);
            expectQuiet("same value");

            System.out.println("UPDATE_QUALITY");
            require(System.in.read() == 'q', "quality update confirmation");
            Report qualityChanged = expectReport("qchg", new boolean[]{false, false, true},
                BdaReasonForInclusion::isQualityChange);
            require(((BdaQuality) qualityChanged.getValues().get(0)).getValidity() ==
                BdaQuality.Validity.INVALID, "reported quality");
            readExpected(connection, quality, BdaQuality.Validity.INVALID);

            connection.startGi(rcb);
            Report gi = expectReport("GI", new boolean[]{true, true, true},
                BdaReasonForInclusion::isGeneralInterrogation);
            require(matches(gi.getValues().get(0), STATUS, Fc.ST) &&
                matches(gi.getValues().get(1), SETPOINT, Fc.SP) &&
                matches(gi.getValues().get(2), QUALITY, Fc.ST), "GI member order");
            require(!((BdaBoolean) gi.getValues().get(0)).getValue() &&
                ((BdaFloat32) gi.getValues().get(1)).getFloat() == 2.5f &&
                ((BdaQuality) gi.getValues().get(2)).getValidity() == BdaQuality.Validity.INVALID,
                "GI values");
            require(qualityChanged.getSqNum() == changed.getSqNum() + 1 &&
                gi.getSqNum() == qualityChanged.getSqNum() + 1, "report sequence");

            connection.disableReporting(rcb);
            connection.cancelUrcbReservation(rcb);
            setpoint.setFloat(3.5f);
            connection.setDataValues(setpoint);
            readExpected(connection, setpoint, 3.5f);
            expectQuiet("disabled URCB");

            try {
                ClientAssociation extra = sap.associate(loopback, port, null, null);
                extra.close();
                throw new AssertionError("second connection was admitted");
            } catch (IOException expected) {
                System.out.println("CAPACITY second association rejected: " + expected.getClass().getSimpleName());
            }
            readExpected(connection, status, false);
            System.out.println("STOP_WITH_ASSOCIATION");
            require(closed.await(4, TimeUnit.SECONDS), "server stop closed client association");
            System.out.println("ASSOCIATION_CLOSED");
        } finally {
            connection.close();
        }
    }

    private static boolean matches(FcModelNode node, String reference, Fc fc) {
        return reference.equals(node.getReference().toString()) && node.getFc() == fc;
    }

    private static void readExpected(ClientAssociation connection, FcModelNode node, Object expected)
        throws Exception {
        connection.getDataValues(node);
        Object value;
        if (node instanceof BdaFloat32) {
            value = ((BdaFloat32) node).getFloat();
        } else if (node instanceof BdaQuality) {
            value = ((BdaQuality) node).getValidity();
        } else {
            value = ((BdaBoolean) node).getValue();
        }
        require(expected.equals(value), "readback " + node.getReference() + " expected " + expected);
    }

    private static void expectDenied(ClientAssociation connection, FcModelNode node, int code, String label)
        throws Exception {
        try {
            connection.setDataValues(node);
        } catch (ServiceError error) {
            require(error.getErrorCode() == code, label + " service error " + error.getErrorCode());
            System.out.println("DENIED " + label + " code=" + error.getErrorCode());
            return;
        }
        throw new AssertionError("write accepted: " + label);
    }

    private void expectQuiet(String label) throws InterruptedException {
        require(reports.poll(250, TimeUnit.MILLISECONDS) == null, "unexpected report: " + label);
        System.out.println("QUIET " + label + " 250ms");
    }

    private Report expectReport(String label, boolean[] mask, Predicate<BdaReasonForInclusion> reason)
        throws InterruptedException {
        Report report = reports.poll(2, TimeUnit.SECONDS);
        require(report != null, "missing " + label);
        require("LAB_EVENTS".equals(report.getRptId()) && DATASET.equals(report.getDataSetRef()) &&
            Long.valueOf(1).equals(report.getConfRev()), "report identity for " + label + ": " +
            report.getRptId() + ", " + report.getDataSetRef() + ", " + report.getConfRev());
        require(Arrays.equals(mask, report.getInclusionBitString()), "inclusion for " + label);
        require(report.getReasonCodes().size() == report.getValues().size() &&
            report.getReasonCodes().stream().allMatch(reason), "reason for " + label);
        System.out.println("REPORT " + label + " sq=" + report.getSqNum() + " mask=" + Arrays.toString(mask));
        return report;
    }

    private static void require(boolean condition, String description) {
        if (!condition) {
            throw new AssertionError(description);
        }
    }
}
