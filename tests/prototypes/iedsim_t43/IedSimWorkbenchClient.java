import com.beanit.iec61850bean.*;
import java.io.IOException;
import java.net.InetAddress;
import java.time.Instant;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

/** Independent MMS peer for the actual Qt workbench, using the T4.2 pinned client. */
public final class IedSimWorkbenchClient implements ClientEventListener {
    private final ArrayBlockingQueue<Report> reports = new ArrayBlockingQueue<>(8);
    private final CountDownLatch closed = new CountDownLatch(1);

    public static void main(String[] args) throws Exception {
        new IedSimWorkbenchClient().run(Integer.parseInt(args[0]));
    }
    @Override public void newReport(Report report) { require(reports.offer(report), "report queue"); }
    @Override public void associationClosed(IOException error) { closed.countDown(); }

    private void run(int port) throws Exception {
        ClientSap sap = new ClientSap(); sap.setResponseTimeout(2000); sap.setMessageFragmentTimeout(2000);
        ClientAssociation association = sap.associate(InetAddress.getByName("127.0.0.1"), port, null, this);
        try {
            ServerModel model = association.retrieveModel();
            BdaFloat32 value = (BdaFloat32)model.findModelNode("LAB_DOMAIN/GGIO1.Set1.setMag.f", Fc.SP);
            Urcb rcb = model.getUrcb("LAB_DOMAIN/LLN0.Events01");
            association.getDataValues(value); require(value.getFloat() == 1.5f, "initial value");
            association.reserveUrcb(rcb); association.enableReporting(rcb);
            value.setFloat(2.5f); association.setDataValues(value);
            change(2.5f); System.out.println("REMOTE_UPDATED");
            change(3.25f); association.getDataValues(value); require(value.getFloat() == 3.25f, "GUI readback");
            association.startGi(rcb);
            Report gi = reports.poll(5, TimeUnit.SECONDS);
            require(gi != null && gi.getValues().size() == 3 && gi.getReasonCodes().stream().allMatch(BdaReasonForInclusion::isGeneralInterrogation), "GI");
            System.out.println("LOCAL_CONFIRMED");
            Report quality = reports.poll(8, TimeUnit.SECONDS);
            require(quality != null && quality.getValues().size() == 1 && quality.getReasonCodes().get(0).isQualityChange(), "qchg");
            require(((BdaQuality)quality.getValues().get(0)).getValidity() == BdaQuality.Validity.INVALID, "qchg value");
            System.out.println("QUALITY_CONFIRMED");
            BdaTimestamp stamp = (BdaTimestamp)model.findModelNode("LAB_DOMAIN/GGIO1.Ind1.t", Fc.ST);
            for (int i = 0; i < 40; ++i) {
                association.getDataValues(stamp);
                if (stamp.getInstant().equals(Instant.parse("2026-12-17T08:00:01Z"))) break;
                Thread.sleep(100);
            }
            require(stamp.getInstant().equals(Instant.parse("2026-12-17T08:00:01Z")) && stamp.getClockNotSynchronized(), "timestamp readback");
            System.out.println("TIMESTAMP_CONFIRMED");
            require(closed.await(15, TimeUnit.SECONDS), "workbench stop closes association");
            System.out.println("ASSOCIATION_CLOSED");
        } finally { association.close(); }
    }
    private void change(float expected) throws InterruptedException {
        Report event = reports.poll(8, TimeUnit.SECONDS);
        require(event != null && event.getValues().size() == 1 && event.getReasonCodes().get(0).isDataChange(), "dchg");
        require(((BdaFloat32)event.getValues().get(0)).getFloat() == expected, "dchg value " + expected);
    }
    private static void require(boolean condition, String message) { if (!condition) throw new AssertionError(message); }
}
