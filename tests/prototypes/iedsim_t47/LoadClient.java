import com.beanit.iec61850bean.*;
import java.io.IOException;
import java.net.InetAddress;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.locks.LockSupport;

public final class LoadClient implements ClientEventListener {
    private final ArrayBlockingQueue<Report> events = new ArrayBlockingQueue<>(8);
    private volatile long received;
    private volatile boolean failed;
    public void newReport(Report event) {
        received = System.nanoTime();
        if (!events.offer(event)) failed = true;
    }
    public void associationClosed(IOException error) { failed = true; }

    public static void main(String[] args) throws Exception {
        new LoadClient().run(Integer.parseInt(args[0]), Integer.parseInt(args[1]), Integer.parseInt(args[2]));
    }

    private void run(int port, int seconds, int id) throws Exception {
        ClientSap sap = new ClientSap();
        sap.setResponseTimeout(2000);
        ClientAssociation link = sap.associate(InetAddress.getByName("127.0.0.1"), port, null, this);
        try {
            ServerModel model = link.retrieveModel();
            BdaFloat32 value = (BdaFloat32) model.findModelNode("LAB_DOMAIN/GGIO1.Set1.setMag.f", Fc.SP);
            if (id == 0) {
                Urcb rcb = model.getUrcb("LAB_DOMAIN/LLN0.Events01");
                link.reserveUrcb(rcb);
                link.enableReporting(rcb);
            }
            System.out.println("READY");
            if (System.in.read() != 's') throw new IOException("start gate");
            long first = System.nanoTime();
            StringBuilder result = new StringBuilder();
            for (int tick = 0; tick < 20 * seconds; ++tick) {
                long due = first + tick * 50000000L;
                long remaining;
                while ((remaining = due - System.nanoTime()) > 0) LockSupport.parkNanos(remaining);
                long start = System.nanoTime();
                if (failed) throw new IOException("association or queue failure");
                if (tick % 20 == 0 && id == 0) {
                    value.setFloat(tick % 40 == 0 ? 2.5f : 3.25f);
                    link.setDataValues(value);
                    Report event = events.poll(2, TimeUnit.SECONDS);
                    if (event == null || event.getValues().size() != 1 ||
                        !event.getReasonCodes().get(0).isDataChange() ||
                        !((BdaFloat32) event.getValues().get(0)).getFloat().equals(value.getFloat()))
                        throw new IOException("unexpected report: " + event + " expected " + value.getFloat());
                    result.append("W ").append(received - start);
                } else {
                    link.getDataValues(value);
                    if (!Float.isFinite(value.getFloat())) throw new IOException("invalid read");
                    result.append("R ").append(System.nanoTime() - start);
                }
                result.append(' ').append(start - due).append('\n');
                if (tick % 20 == 19) {
                    System.out.print(result);
                    result.setLength(0);
                }
            }
            System.out.println("PASS " + (System.nanoTime() - first));
        } finally { link.close(); }
    }
}
