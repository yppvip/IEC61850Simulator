#include <winsock2.h>
#include <windows.h>

#include "iec61850_client.h"
#include "iec61850_dynamic_model.h"
#include "iec61850_server.h"
#include "mms_type_spec.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static const char* Loopback = "127.0.0.1";
static const char* Domain = "P0IEDLD0";
static const char* LogicalNodeZero = "P0IEDLD0/LLN0";
static const char* Indication = "P0IEDLD0/GGIO1.Ind1.stVal";
static const char* Delayed = "P0IEDLD0/GGIO1.Ind2.stVal";

static SOCKET ListenOnLoopback(int* port)
{
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    CHECK(listener != INVALID_SOCKET);
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(bind(listener, (struct sockaddr*)&address, sizeof(address)) == 0);
    CHECK(listen(listener, 4) == 0);
    int length = sizeof(address);
    CHECK(getsockname(listener, (struct sockaddr*)&address, &length) == 0);
    *port = ntohs(address.sin_port);
    return listener;
}

static void CheckTcpListener(int port)
{
    SOCKET client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    CHECK(client != INVALID_SOCKET);
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons((u_short)port);
    int result = connect(client, (struct sockaddr*)&address, sizeof(address));
    printf("TCP listener at loopback port %d: result=%d error=%d\n",
        port, result, result == 0 ? 0 : WSAGetLastError());
    closesocket(client);
    CHECK(result == 0);
}

static void CheckDirectory(LinkedList entries, IedClientError error, const char* expected)
{
    fprintf(stdout, "Directory entry: %s (error=%d)\n", expected, (int)error);
    CHECK(error == IED_ERROR_OK && entries);
    bool found = false;
    for (LinkedList entry = LinkedList_getNext(entries); entry; entry = LinkedList_getNext(entry)) {
        if (strcmp(LinkedList_getData(entry), expected) == 0)
            found = true;
    }
    LinkedList_destroy(entries);
    CHECK(found);
}

static MmsDataAccessError CheckReadAccess(LogicalDevice* device, LogicalNode* node,
    DataObject* object, FunctionalConstraint fc, ClientConnection connection, void* parameter)
{
    (void)device;
    (void)node;
    (void)fc;
    (void)connection;
    (void)parameter;
    if (object && strcmp(object->name, "Ind2") == 0)
        Sleep(800);
    if (object && strcmp(object->name, "Ind3") == 0)
        return DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED;
    return DATA_ACCESS_ERROR_SUCCESS;
}

struct NamePage {
    HANDLE ready;
    LinkedList entries;
    IedClientError error;
    bool moreFollows;
};

static void RecordNamePage(uint32_t invokeId, void* parameter, IedClientError error,
    LinkedList entries, bool moreFollows)
{
    (void)invokeId;
    struct NamePage* page = parameter;
    page->entries = entries;
    page->error = error;
    page->moreFollows = moreFollows;
    SetEvent(page->ready);
}

static void CheckSampledValues(IedConnection client)
{
    IedClientError error = IED_ERROR_UNKNOWN;
    LinkedList entries = IedConnection_getLogicalNodeDirectory(client, &error, LogicalNodeZero, ACSI_CLASS_MSVCB);
    printf("High-level MSVCB directory: error=%d count=%d\n", (int)error, entries ? LinkedList_size(entries) : 0);
    if (entries)
        LinkedList_destroy(entries);

    // MMS domain pages expose the MS/US items even when the ACSI directory helper omits them.
    struct NamePage page = {0};
    page.ready = CreateEvent(NULL, TRUE, FALSE, NULL);
    CHECK(page.ready);
    IedConnection_getLogicalDeviceVariablesAsync(client, &error, Domain, NULL, NULL, RecordNamePage, &page);
    CHECK(error == IED_ERROR_OK);
    CHECK(WaitForSingleObject(page.ready, 1500) == WAIT_OBJECT_0);
    CloseHandle(page.ready);
    CHECK(!page.moreFollows);
    CheckDirectory(page.entries, page.error, "LLN0$MS$Samples");

    ClientSVControlBlock sv = ClientSVControlBlock_create(client, "P0IEDLD0/LLN0.Samples");
    CHECK(sv);
    CHECK(strcmp(ClientSVControlBlock_getMsvID(sv), "P0_SV") == 0);
    CHECK(ClientSVControlBlock_getLastComError(sv) == IED_ERROR_OK);
    ClientSVControlBlock_destroy(sv);
}

static void CheckModel(IedConnection client)
{
    IedClientError error = IED_ERROR_UNKNOWN;
    LinkedList entries = IedConnection_getServerDirectory(client, &error, false);
    CheckDirectory(entries, error, Domain);
    entries = IedConnection_getLogicalDeviceDirectory(client, &error, Domain);
    CheckDirectory(entries, error, "GGIO1");
    entries = IedConnection_getLogicalNodeDirectory(client, &error, "P0IEDLD0/GGIO1", ACSI_CLASS_DATA_OBJECT);
    CheckDirectory(entries, error, "Ind1");
    entries = IedConnection_getDataDirectoryFC(client, &error, "P0IEDLD0/GGIO1.Ind1");
    CheckDirectory(entries, error, "stVal[ST]");

    MmsVariableSpecification* spec = IedConnection_getVariableSpecification(client, &error, Indication, IEC61850_FC_ST);
    CHECK(error == IED_ERROR_OK && spec);
    CHECK(MmsVariableSpecification_getType(spec) == MMS_BOOLEAN);
    MmsVariableSpecification_destroy(spec);

    entries = IedConnection_getLogicalNodeDirectory(client, &error, LogicalNodeZero, ACSI_CLASS_DATA_SET);
    CheckDirectory(entries, error, "Events");
    bool deletable = true;
    entries = IedConnection_getDataSetDirectory(client, &error, "P0IEDLD0/LLN0.Events", &deletable);
    CheckDirectory(entries, error, "P0IEDLD0/GGIO1.Ind1.stVal[ST]");
    CHECK(!deletable);

    entries = IedConnection_getLogicalNodeDirectory(client, &error, LogicalNodeZero, ACSI_CLASS_URCB);
    CheckDirectory(entries, error, "Events01");
    ClientReportControlBlock report = IedConnection_getRCBValues(client, &error, "P0IEDLD0/LLN0.RP.Events01", NULL);
    CHECK(error == IED_ERROR_OK && report);
    CHECK(strcmp(ClientReportControlBlock_getRptId(report), "P0_RPT") == 0);
    CHECK(!ClientReportControlBlock_getRptEna(report));
    ClientReportControlBlock_destroy(report);

    entries = IedConnection_getLogicalNodeDirectory(client, &error, LogicalNodeZero, ACSI_CLASS_GoCB);
    CheckDirectory(entries, error, "EventsGo");
    ClientGooseControlBlock goose = IedConnection_getGoCBValues(client, &error, "P0IEDLD0/LLN0.EventsGo", NULL);
    CHECK(error == IED_ERROR_OK && goose);
    CHECK(strcmp(ClientGooseControlBlock_getGoID(goose), "P0_GO") == 0);
    CHECK(!ClientGooseControlBlock_getGoEna(goose));
    ClientGooseControlBlock_destroy(goose);

    CheckSampledValues(client);
    puts("Read-only model, member, URCB, GoCB and MSVCB checks passed");
}

static void CheckErrors(IedConnection client)
{
    IedClientError error = IED_ERROR_OK;
    MmsValue* value = IedConnection_readObject(client, &error, "P0IEDLD0/GGIO1.Ind3.stVal", IEC61850_FC_ST);
    CHECK(value && error == IED_ERROR_OK && MmsValue_getType(value) == MMS_DATA_ACCESS_ERROR);
    CHECK(MmsValue_getDataAccessError(value) == DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED);
    printf("Denied read: service=%d access=%d\n", (int)error, (int)MmsValue_getDataAccessError(value));
    MmsValue_delete(value);
    value = IedConnection_readObject(client, &error, "P0IEDLD0/GGIO1.Absent.stVal", IEC61850_FC_ST);
    CHECK(value && error == IED_ERROR_OK && MmsValue_getType(value) == MMS_DATA_ACCESS_ERROR);
    CHECK(MmsValue_getDataAccessError(value) == DATA_ACCESS_ERROR_OBJECT_NONE_EXISTENT);
    printf("Missing read: service=%d access=%d\n", (int)error, (int)MmsValue_getDataAccessError(value));
    MmsValue_delete(value);
    IedConnection_setRequestTimeout(client, 250);
    ULONGLONG started = GetTickCount64();
    value = IedConnection_readObject(client, &error, Delayed, IEC61850_FC_ST);
    ULONGLONG elapsed = GetTickCount64() - started;
    printf("Request timeout: error=%d elapsed=%llu ms\n", (int)error, elapsed);
    CHECK(!value && error == IED_ERROR_TIMEOUT && elapsed < 750);
}

static void WaitForAssociation(IedConnection client, bool driveLocally)
{
    ULONGLONG deadline = GetTickCount64() + 2000;
    IedConnectionState state = IedConnection_getState(client);
    while ((state == IED_STATE_CONNECTING || state == IED_STATE_CLOSING) && GetTickCount64() < deadline) {
        if (driveLocally)
            IedConnection_tick(client);
        Sleep(2);
        state = IedConnection_getState(client);
    }
    CHECK(state == IED_STATE_CONNECTED || state == IED_STATE_CLOSED);
}

static void StartAssociation(IedConnection client, int port, int connectTimeout)
{
    IedConnection_setLocalAddress(client, Loopback, 0);
    IedConnection_setConnectTimeout(client, connectTimeout);
    IedClientError error = IED_ERROR_OK;
    IedConnection_connectAsync(client, &error, Loopback, port);
    CHECK(error == IED_ERROR_OK);
}

struct ReadCompletion {
    int count;
    IedClientError error;
    bool hasValue;
};

static void RecordCompletion(uint32_t invokeId, void* parameter, IedClientError error, MmsValue* value)
{
    (void)invokeId;
    struct ReadCompletion* completion = parameter;
    completion->count++;
    completion->error = error;
    completion->hasValue = value != NULL;
    if (value)
        MmsValue_delete(value);
}

static void CheckCancelPendingRead(int port)
{
    IedConnection client = IedConnection_createEx(NULL, false);
    CHECK(client);
    StartAssociation(client, port, 1000);
    IedConnection_setRequestTimeout(client, 2000);
    WaitForAssociation(client, true);
    CHECK(IedConnection_getState(client) == IED_STATE_CONNECTED);
    struct ReadCompletion completion = {0};
    IedClientError error = IED_ERROR_OK;
    IedConnection_readObjectAsync(client, &error, Delayed, IEC61850_FC_ST, RecordCompletion, &completion);
    CHECK(error == IED_ERROR_OK);
    IedConnection_tick(client);
    CHECK(completion.count == 0);
    ULONGLONG started = GetTickCount64();
    IedConnection_close(client);
    CHECK(IedConnection_getState(client) == IED_STATE_CLOSED);
    IedConnection_destroy(client);
    ULONGLONG elapsed = GetTickCount64() - started;
    printf("Cancel pending read: released in %llu ms, completion callbacks=%d error=%d value=%d\n",
        elapsed, completion.count, (int)completion.error, (int)completion.hasValue);
    CHECK(elapsed < 500);
    CHECK(completion.count == 1 && completion.error != IED_ERROR_OK && !completion.hasValue);
}

static void CheckSilentPeer(void)
{
    int port;
    SOCKET listener = ListenOnLoopback(&port);
    IedConnection client = IedConnection_createEx(NULL, false);
    CHECK(client);
    IedConnection_setRequestTimeout(client, 250);
    ULONGLONG started = GetTickCount64();
    StartAssociation(client, port, 250);
    WaitForAssociation(client, true);
    ULONGLONG elapsed = GetTickCount64() - started;
    printf("TCP listener without MMS: state=%d elapsed=%llu ms\n", (int)IedConnection_getState(client), elapsed);
    CHECK(IedConnection_getState(client) == IED_STATE_CLOSED && elapsed >= 200 && elapsed < 2000);
    IedConnection_destroy(client);

    client = IedConnection_createEx(NULL, false);
    CHECK(client);
    StartAssociation(client, port, 2000);
    CHECK(IedConnection_getState(client) == IED_STATE_CONNECTING);
    started = GetTickCount64();
    IedConnection_destroy(client);
    elapsed = GetTickCount64() - started;
    printf("Cancel connecting session: released in %llu ms\n", elapsed);
    CHECK(elapsed < 500);
    closesocket(listener);
}

static void WaitForServerRelease(IedServer server)
{
    ULONGLONG deadline = GetTickCount64() + 2000;
    while (IedServer_getNumberOfOpenConnections(server) != 0 && GetTickCount64() < deadline)
        Sleep(10);
    CHECK(IedServer_getNumberOfOpenConnections(server) == 0);
}

int main(void)
{
    WSADATA winsock;
    CHECK(WSAStartup(MAKEWORD(2, 2), &winsock) == 0);
    int port;
    SOCKET reservation = ListenOnLoopback(&port);
    closesocket(reservation);

    IedModel* model = IedModel_create("P0IED");
    LogicalDevice* device = LogicalDevice_create("LD0", model);
    LogicalNode* lln0 = LogicalNode_create("LLN0", device);
    LogicalNode* ggio1 = LogicalNode_create("GGIO1", device);
    CDC_SPS_create("Ind1", (ModelNode*)ggio1, 0);
    CDC_SPS_create("Ind2", (ModelNode*)ggio1, 0);
    CDC_SPS_create("Ind3", (ModelNode*)ggio1, 0);
    DataSet* events = DataSet_create("Events", lln0);
    DataSetEntry_create(events, "GGIO1$ST$Ind1$stVal", -1, NULL);
    ReportControlBlock_create("Events01", lln0, "P0_RPT", false, "Events", 1, 0, 0, 0, 0);
    GSEControlBlock_create("EventsGo", lln0, "P0_GO", "Events", 1, false, 20, 1000);
    SVControlBlock_create("Samples", lln0, "P0_SV", "Events", 1, 0, 80, 0, false);

    IedServer server = IedServer_create(model);
    CHECK(server);
    IedServer_setLocalIpAddress(server, Loopback);
    IedServer_setReadAccessHandler(server, CheckReadAccess, NULL);
    IedServer_start(server, port);
    CHECK(IedServer_isRunning(server));
    CheckTcpListener(port);
    IedConnection client = IedConnection_create();
    CHECK(client);
    IedConnection_setRequestTimeout(client, 1000);
    ULONGLONG started = GetTickCount64();
    StartAssociation(client, port, 1000);
    WaitForAssociation(client, false);
    printf("MMS association: state=%d elapsed=%llu ms\n",
        (int)IedConnection_getState(client), GetTickCount64() - started);
    CHECK(IedConnection_getState(client) == IED_STATE_CONNECTED);
    CheckModel(client);
    CheckErrors(client);
    IedConnection_destroy(client);
    WaitForServerRelease(server);
    CheckCancelPendingRead(port);
    WaitForServerRelease(server);
    IedServer_stop(server);
    IedServer_destroy(server);
    IedModel_destroy(model);
    CheckSilentPeer();
    WSACleanup();
    puts("All loopback checks passed");
    return EXIT_SUCCESS;
}
