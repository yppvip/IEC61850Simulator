#include <windows.h>

#include "iec61850_dynamic_model.h"
#include "iec61850_server.h"
#include "iec61850_cdc.h"
#include "iec61850_client.h"

#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

typedef struct {
    IedModel* model;
    IedServer server;
    DataAttribute* setpoint;
    DataAttribute* quality;
    DWORD owner;
    unsigned accepted;
    unsigned rejected;
    unsigned connected;
    unsigned disconnected;
} Probe;

static MmsDataAccessError WriteSetpoint(DataAttribute* attribute, MmsValue* value,
    ClientConnection connection, void* parameter)
{
    Probe* probe = parameter;
    REQUIRE(GetCurrentThreadId() == probe->owner);
    REQUIRE(connection && attribute == probe->setpoint);
    if (MmsValue_getType(value) != MMS_FLOAT || !(MmsValue_toFloat(value) >= 0.0f &&
            MmsValue_toFloat(value) <= 100.0f)) {
        ++probe->rejected;
        return DATA_ACCESS_ERROR_OBJECT_VALUE_INVALID;
    }

    IedServer_updateFloatAttributeValue(probe->server, attribute, MmsValue_toFloat(value));
    ++probe->accepted;
    return DATA_ACCESS_ERROR_SUCCESS_NO_UPDATE;
}

static void RecordConnection(IedServer server, ClientConnection connection,
    bool connected, void* parameter)
{
    Probe* probe = parameter;
    REQUIRE(GetCurrentThreadId() == probe->owner);
    REQUIRE(server == probe->server && connection);
    if (connected)
        ++probe->connected;
    else
        ++probe->disconnected;
}

static void Start(Probe* probe, int port)
{
    *probe = (Probe){0};
    probe->owner = GetCurrentThreadId();
    probe->model = IedModel_create("LAB_IED");
    REQUIRE(probe->model);
    LogicalDevice* ld = LogicalDevice_create("LD0", probe->model);
    REQUIRE(ld);
    LogicalNode* lln0 = LogicalNode_create("LLN0", ld);
    LogicalNode* ggio = LogicalNode_create("GGIO1", ld);
    REQUIRE(lln0 && ggio);
    DataObject* setpoint = CDC_ASG_create("Set1", (ModelNode*) ggio, 0, false);
    DataObject* otherSetpoint = CDC_ASG_create("Set2", (ModelNode*) ggio, 0, false);
    DataObject* indication = CDC_SPS_create("Ind1", (ModelNode*) ggio, 0);
    REQUIRE(setpoint && otherSetpoint && indication);

    probe->setpoint = (DataAttribute*) ModelNode_getChild((ModelNode*) setpoint, "setMag.f");
    DataAttribute* other = (DataAttribute*) ModelNode_getChild((ModelNode*) otherSetpoint, "setMag.f");
    DataAttribute* status = (DataAttribute*) ModelNode_getChild((ModelNode*) indication, "stVal");
    probe->quality = (DataAttribute*) ModelNode_getChild((ModelNode*) indication, "q");
    REQUIRE(probe->setpoint && other && status && probe->quality);

    DataSet* events = DataSet_create("Events", lln0);
    REQUIRE(events);
    REQUIRE(DataSetEntry_create(events, "GGIO1$ST$Ind1$stVal", -1, NULL));
    REQUIRE(DataSetEntry_create(events, "GGIO1$SP$Set1$setMag$f", -1, NULL));
    REQUIRE(DataSetEntry_create(events, "GGIO1$ST$Ind1$q", -1, NULL));
    REQUIRE(ReportControlBlock_create("Events01", lln0, "LAB_EVENTS", false, "Events", 1,
        TRG_OPT_DATA_CHANGED | TRG_OPT_QUALITY_CHANGED | TRG_OPT_GI,
        RPT_OPT_SEQ_NUM | RPT_OPT_REASON_FOR_INCLUSION | RPT_OPT_DATA_SET | RPT_OPT_CONF_REV, 0, 0));

    IedServerConfig config = IedServerConfig_create();
    REQUIRE(config);
    IedServerConfig_setMaxMmsConnections(config, 1);
    probe->server = IedServer_createWithConfig(probe->model, NULL, config);
    IedServerConfig_destroy(config);
    REQUIRE(probe->server);
    IedServer_setConnectionIndicationHandler(probe->server, RecordConnection, probe);
    IedServer_setWriteAccessPolicy(probe->server, IEC61850_FC_SP, ACCESS_POLICY_DENY);
    IedServer_handleWriteAccess(probe->server, probe->setpoint, WriteSetpoint, probe);
    IedServer_updateFloatAttributeValue(probe->server, probe->setpoint, 1.5f);
    IedServer_updateFloatAttributeValue(probe->server, other, 9.0f);
    IedServer_updateBooleanAttributeValue(probe->server, status, false);
    IedServer_updateQuality(probe->server, probe->quality, QUALITY_VALIDITY_GOOD);
    IedServer_setLocalIpAddress(probe->server, "127.0.0.1");
    IedServer_startThreadless(probe->server, port);
    printf("START pid=%lu libraryRunning=%d\n", (unsigned long) GetCurrentProcessId(),
        IedServer_isRunning(probe->server));
}

static void Stop(Probe* probe)
{
    ULONGLONG start = GetTickCount64();
    int active = IedServer_getNumberOfOpenConnections(probe->server);
    IedServer_stopThreadless(probe->server);
    IedServer_destroy(probe->server);
    IedModel_destroy(probe->model);
    probe->server = NULL;

    DWORD handles;
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &handles));
    printf("STOP active=%d connected=%u disconnected=%u accepted=%u rejected=%u handles=%lu ms=%llu\n",
        active, probe->connected, probe->disconnected, probe->accepted, probe->rejected,
        (unsigned long) handles, (unsigned long long) (GetTickCount64() - start));
}

static int ReadCommand(void)
{
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD available;
    if (!PeekNamedPipe(input, NULL, 0, NULL, &available, NULL))
        return 'x';
    if (available == 0)
        return 0;

    unsigned char command;
    DWORD count;
    if (!ReadFile(input, &command, 1, &count, NULL) || count != 1)
        return 'x';
    return command;
}

int main(int argc, char** argv)
{
    REQUIRE(argc == 2);
    char* end;
    long port = strtol(argv[1], &end, 10);
    REQUIRE(*end == '\0' && port >= 1024 && port <= 65535);
    setvbuf(stdout, NULL, _IONBF, 0);
    IedConnection inProcessClient = IedConnection_createEx(NULL, false);
    REQUIRE(inProcessClient);
    IedConnection_destroy(inProcessClient);
    Probe probe = {0};
    puts("READY");

    for (;;) {
        switch (ReadCommand()) {
        case 's':
            REQUIRE(!probe.server);
            Start(&probe, (int) port);
            break;
        case 't':
            REQUIRE(probe.server);
            Stop(&probe);
            break;
        case 'q':
            REQUIRE(probe.server);
            IedServer_updateQuality(probe.server, probe.quality, QUALITY_VALIDITY_INVALID);
            puts("QUALITY");
            break;
        case 'x':
            if (probe.server)
                Stop(&probe);
            return EXIT_SUCCESS;
        }

        if (probe.server) {
            if (IedServer_waitReady(probe.server, 5) < 0)
                Sleep(5);
            // The ISO pump also flushes queued reports when there is no new request.
            IedServer_processIncomingData(probe.server);
            IedServer_performPeriodicTasks(probe.server);
        }
        else
            Sleep(2);
    }
}
