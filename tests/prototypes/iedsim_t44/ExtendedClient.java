import com.beanit.iec61850bean.*;
import java.io.IOException;
import java.net.InetAddress;
import java.time.Instant;
import java.util.Arrays;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.function.Predicate;

public final class ExtendedClient implements ClientEventListener {
    private final LinkedBlockingQueue<Report> reports = new LinkedBlockingQueue<>(2048);
    private ClientAssociation association;
    private ServerModel model;
    private static final String DOMAIN = "LAB_DOMAIN/";

    private ExtendedClient(int port) throws Exception {
        ClientSap sap = new ClientSap();
        sap.setResponseTimeout(2000);
        association = sap.associate(InetAddress.getByName("127.0.0.1"), port, null, this);
        model = association.retrieveModel();
    }
    @Override public void newReport(Report report) {
        if ("LAB_BUFFERED".equals(report.getRptId()))
            System.out.println("BUFFER_REPORT seq=" + report.getSqNum() + " overflow=" + report.getBufOvfl());
        require(reports.offer(report), "report queue");
    }
    @Override public void associationClosed(IOException error) {}
    private void close() { association.close(); }
    private static void require(boolean ok, String label) { if (!ok) throw new AssertionError(label); }
    private Report await(String id, Predicate<Report> predicate) throws Exception {
        long deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(4);
        while (System.nanoTime() < deadline) {
            Report report = reports.poll(300, TimeUnit.MILLISECONDS);
            if (report != null && id.equals(report.getRptId()) && predicate.test(report)) return report;
        }
        throw new AssertionError("missing report " + id);
    }
    private static void reject(Throwing run, String label) throws Exception {
        try { run.call(); } catch (ServiceError error) { System.out.println("DENIED " + label + " " + error.getErrorCode()); return; }
        throw new AssertionError("accepted " + label);
    }
    interface Throwing { void call() throws Exception; }
    private BdaFloat32 setpoint() { return (BdaFloat32)model.findModelNode(DOMAIN+"GGIO1.Set1.setMag.f", Fc.SP); }
    private FcModelNode control(String name) { return (FcModelNode)model.findModelNode(DOMAIN+"GGIO1."+name, Fc.CO); }
    private void operation(FcModelNode object, boolean value, int number, boolean interlock) throws Exception {
        operation(object, value, number, interlock, Instant.now());
    }
    private void operation(FcModelNode object, boolean value, int number, boolean interlock, Instant when) throws Exception {
        FcModelNode oper = (FcModelNode)object.getChild("Oper");
        ((BdaBoolean)oper.getChild("ctlVal")).setValue(value);
        ((BdaInt8U)oper.getChild("ctlNum")).setValue((short)number);
        ((BdaTimestamp)oper.getChild("T")).setInstant(when);
        ((BdaCheck)oper.getChild("Check")).setInterlockCheck(interlock);
        association.setDataValues(oper);
    }
    private void readStatus(String name, boolean expected) throws Exception {
        BdaBoolean status = (BdaBoolean)model.findModelNode(DOMAIN+"GGIO1."+name+".stVal", Fc.ST);
        association.getDataValues(status);
        require(status.getValue() == expected, "status " + name);
    }
    private static void multi(int port) throws Exception {
        ExtendedClient first = new ExtendedClient(port), second = new ExtendedClient(port);
        try {
            Urcb primary = first.model.getUrcb(DOMAIN+"LLN0.Events01");
            Urcb competing = second.model.getUrcb(DOMAIN+"LLN0.Events01");
            Urcb independent = second.model.getUrcb(DOMAIN+"LLN0.Disabled01");
            Urcb updates = second.model.getUrcb(DOMAIN+"LLN0.Updates01");
            first.association.reserveUrcb(primary); first.association.enableReporting(primary);
            reject(() -> second.association.reserveUrcb(competing), "URCB ownership");
            second.association.reserveUrcb(independent); second.association.enableReporting(independent);
            second.association.reserveUrcb(updates); second.association.enableReporting(updates);
            BdaFloat32 value = first.setpoint();
            first.association.getDataValues(value);
            first.association.setDataValues(value);
            second.await("LAB_UPDATES", r -> r.getReasonCodes().stream().anyMatch(BdaReasonForInclusion::isDataUpdate));
            second.await("LAB_UPDATES", r -> r.getReasonCodes().stream().allMatch(BdaReasonForInclusion::isIntegrity));
            System.out.println("DUPD INTEGRITY");
            FcModelNode direct = first.control("Ctl1");
            first.operation(direct, true, 1, false);
            first.readStatus("Ind1", true);
            first.await("LAB_EVENTS", r -> r.getReasonCodes().stream().anyMatch(BdaReasonForInclusion::isDataChange));
            second.await("LAB_DISABLED", r -> r.getReasonCodes().stream().anyMatch(BdaReasonForInclusion::isDataChange));
            reject(() -> first.operation(direct, false, 1, false), "duplicate ctlNum");
            reject(() -> first.operation(direct, false, 2, true), "interlock requested");
            reject(() -> first.operation(direct, false, 2, false, Instant.now().minusSeconds(60)), "stale timestamp");
            first.readStatus("Ind1", true);
            FcModelNode sbo = first.control("Ctl2"), other = second.control("Ctl2");
            reject(() -> first.operation(sbo, true, 1, false), "without selection");
            require(first.association.select(sbo), "select");
            require(!second.association.select(other), "select conflict");
            Thread.sleep(700);
            reject(() -> first.operation(sbo, true, 1, false), "expired selection");
            require(second.association.select(other), "select after expiry");
            second.operation(other, true, 1, false);
            second.readStatus("Ctl2", true);
            require(first.association.select(sbo), "select before cancel");
            FcModelNode cancel = (FcModelNode)sbo.getChild("Cancel");
            ((BdaBoolean)cancel.getChild("ctlVal")).setValue(false);
            ((BdaInt8U)cancel.getChild("ctlNum")).setValue((short)2);
            ((BdaTimestamp)cancel.getChild("T")).setInstant(Instant.now());
            first.association.setDataValues(cancel);
            reject(() -> first.operation(sbo, false, 2, false), "after cancel");
            require(second.association.select(other), "select after cancellation");
            second.close();
            Thread.sleep(100);
            require(first.association.select(sbo), "select after disconnect");
            System.out.println("CONTROL_OK");
            require(System.in.read() == 'c', "host runtime check");
        } finally { first.close(); second.close(); }
    }
    private static void buffered(int port) throws Exception {
        ExtendedClient first = new ExtendedClient(port);
        byte[] entry;
        byte[] resumedEntry;
        try {
            Brcb report = first.model.getBrcb(DOMAIN+"LLN0.Buffered01");
            first.association.enableReporting(report);
            first.association.startGi(report);
            Report gi = first.await("LAB_BUFFERED", r -> r.getReasonCodes().stream().allMatch(BdaReasonForInclusion::isGeneralInterrogation));
            require(gi.getEntryId() != null, "entry ID");
            entry = gi.getEntryId().getValue().clone();
        } finally { first.close(); }
        System.out.println("DISCONNECTED");
        require(System.in.read() == 'v', "offline update");
        ExtendedClient second = new ExtendedClient(port);
        try {
            Brcb report = second.model.getBrcb(DOMAIN+"LLN0.Buffered01");
            report.getEntryId().setValue(entry);
            second.association.setDataValues(report.getEntryId());
            second.association.enableReporting(report);
            Report resumed = second.await("LAB_BUFFERED", r -> r.getValues().stream().anyMatch(v -> v instanceof BdaFloat32 && ((BdaFloat32)v).getFloat() == 4.5f));
            require(resumed.getEntryId() != null && !Arrays.equals(entry, resumed.getEntryId().getValue()), "resume entry");
            resumedEntry = resumed.getEntryId().getValue().clone();
            second.association.disableReporting(report);
            report.getEntryId().setValue(new byte[]{1,2,3,4,5,6,7,8});
            reject(() -> second.association.setDataValues(report.getEntryId()), "unknown entry");
            report.getPurgeBuf().setValue(true);
            second.association.setDataValues(report.getPurgeBuf());
            System.out.println("BUFFER_RESUME_PURGE");
        } finally { second.close(); }
        long disconnectedAt = System.nanoTime();
        System.out.println("FILL_BUFFER");
        require(System.in.read() == 'n', "overflow fill");
        System.out.println("FILLED_MS " + TimeUnit.NANOSECONDS.toMillis(System.nanoTime() - disconnectedAt));
        ExtendedClient third = new ExtendedClient(port);
        try {
            Brcb report = third.model.getBrcb(DOMAIN+"LLN0.Buffered01");
            System.out.println("RECONNECTED_MS " + TimeUnit.NANOSECONDS.toMillis(System.nanoTime() - disconnectedAt));
            report.getEntryId().setValue(resumedEntry);
            reject(() -> third.association.setDataValues(report.getEntryId()), "evicted entry");
            System.out.println("RETRY_MS " + TimeUnit.NANOSECONDS.toMillis(System.nanoTime() - disconnectedAt));
            report.getEntryId().setValue(new byte[8]);
            third.association.setDataValues(report.getEntryId());
            third.association.enableReporting(report);
            // Beanit can dispatch callbacks out of order. Check the first report by
            // its sequence number on this newly enabled association.
            Report recovered = third.await("LAB_BUFFERED", r -> r.getSqNum() == 0 && r.getEntryId() != null);
            require(!Arrays.equals(resumedEntry, recovered.getEntryId().getValue()), "new entry after overflow");
            require(Boolean.TRUE.equals(recovered.getBufOvfl()), "wire overflow bit");
            System.out.println("WIRE_OVERFLOW");
            resumedEntry = recovered.getEntryId().getValue().clone();
        } finally { third.close(); }
        System.out.println("WAIT_EXPIRY");
        require(System.in.read() == 'e', "expiry wait");
        ExtendedClient fourth = new ExtendedClient(port);
        try {
            Brcb report = fourth.model.getBrcb(DOMAIN+"LLN0.Buffered01");
            report.getEntryId().setValue(resumedEntry);
            reject(() -> fourth.association.setDataValues(report.getEntryId()), "expired resume");
            reject(() -> fourth.association.enableReporting(report), "expired enable");
            report.getPurgeBuf().setValue(true);
            fourth.association.setDataValues(report.getPurgeBuf());
            fourth.association.enableReporting(report);
            fourth.association.startGi(report);
            fourth.await("LAB_BUFFERED", r -> r.getReasonCodes().stream().allMatch(BdaReasonForInclusion::isGeneralInterrogation));
            System.out.println("EXPIRED_PURGE_GI");
        } finally { fourth.close(); }
    }
    public static void main(String[] args) throws Exception {
        int port = Integer.parseInt(args[0]);
        if ("multi".equals(args[1])) multi(port); else buffered(port);
        System.out.println("PASS");
    }
}
