#include "ModelReadResultView.hpp"

#include "AppSettings.hpp"
#include "SclTableInteraction.hpp"
#include "UiText.hpp"

#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabBar>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace iec61850sim {
namespace {
constexpr int PageSize = 100;
const char* Titles[] = {"MMS 模型", "数据集", "报告", "GOOSE", "SV"};

QString StatusText(OnlineStatus status)
{
    switch (status) {
    case OnlineStatus::Unread: return UiText("未读取");
    case OnlineStatus::Available: return UiText("已读取");
    case OnlineStatus::Partial: return UiText("部分完成");
    case OnlineStatus::Denied: return UiText("访问被拒绝");
    case OnlineStatus::Unsupported: return UiText("不支持");
    case OnlineStatus::Missing: return UiText("对象不存在");
    case OnlineStatus::Timeout: return UiText("读取超时");
    case OnlineStatus::Disconnected: return UiText("会话断开");
    case OnlineStatus::Limited: return UiText("读取预算已用尽");
    case OnlineStatus::Unknown: return UiText("未知");
    case OnlineStatus::Canceled: return UiText("已取消");
    }
    return {};
}

QString ServiceText(const QString& service)
{
    if (service == "domains") return UiText("MMS 域目录");
    if (service == "variable-names") return UiText("变量目录");
    if (service == "data-set-names") return UiText("数据集目录");
    if (service == "data-set-members") return UiText("数据集成员");
    if (service == "control-type" || service == "variable-type") return UiText("MMS 类型");
    if (service == "control-fields") return UiText("控制块字段");
    if (service == "read-scope") return UiText("读取范围");
    return UiText("类型展开");
}

QString MemberReference(const OnlineRecord& row)
{
    QString reference = row.memberDomain + '/' + row.memberItem;
    if (row.arrayIndex >= 0)
        reference += QStringLiteral("[%1]").arg(row.arrayIndex);
    if (!row.component.isEmpty())
        reference += '$' + row.component;
    return QStringLiteral("%1 · %2").arg(row.memberOrdinal).arg(reference);
}

QLabel* TextLabel()
{
    auto* label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return label;
}

QPushButton* Action(QLayout* layout, const char* name)
{
    auto* button = new QPushButton;
    button->setObjectName(name);
    button->setMinimumHeight(28);
    layout->addWidget(button);
    return button;
}
}

ModelReadResultView::ModelReadResultView(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    m_summary = TextLabel();
    m_summary->setObjectName("OnlineModelSummary");
    layout->addWidget(m_summary);
    m_categories = new QTabBar;
    m_categories->setObjectName("OnlineModelCategories");
    m_categories->setUsesScrollButtons(true);
    for (auto title : Titles)
        m_categories->addTab(UiText(title));
    layout->addWidget(m_categories);
    auto* query = new QHBoxLayout;
    m_find = new QLineEdit;
    m_find->setObjectName("OnlineModelFilter");
    m_find->setMaxLength(256);
    m_find->setClearButtonEnabled(true);
    m_find->setMinimumHeight(28);
    query->addWidget(m_find, 1);
    m_findButton = Action(query, "OnlineModelApplyFilter");
    m_cancel = Action(query, "OnlineModelCancel");
    layout->addLayout(query);

    m_table = new QTableWidget(0, 5);
    m_table->setObjectName("OnlineModelRecords");
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setWordWrap(true);
    m_table->setTextElideMode(Qt::ElideNone);
    m_table->setMinimumSize(0, 100);
    m_table->verticalHeader()->setMinimumSectionSize(26);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setColumnWidth(0, 135);
    m_table->setColumnWidth(1, 260);
    m_table->setColumnWidth(2, 55);
    m_table->setColumnWidth(3, 110);
    auto* interaction = new SclTableInteraction(m_table);
    interaction->SetModel(m_table->model());
    interaction->SetEnabled(true);
    layout->addWidget(m_table, 1);

    auto* actions = new QHBoxLayout;
    m_previous = Action(actions, "OnlineModelPrevious");
    m_next = Action(actions, "OnlineModelNext");
    m_pageLabel = TextLabel();
    actions->addWidget(m_pageLabel, 1);
    m_save = Action(actions, "OnlineModelExportJson");
    m_saveCsv = Action(actions, "OnlineModelExportCsv");
    layout->addLayout(actions);
    m_exportNotice = TextLabel();
    m_exportNotice->setObjectName("OnlineModelExportStatus");
    m_exportNotice->hide();
    layout->addWidget(m_exportNotice);

    connect(m_categories, &QTabBar::currentChanged, this, &ModelReadResultView::RequestRows);
    connect(m_find, &QLineEdit::returnPressed, this, &ModelReadResultView::RequestRows);
    connect(m_find, &QLineEdit::textChanged, this, [this](const QString& value) {
        if (value.isEmpty())
            RequestRows();
    });
    connect(m_findButton, &QPushButton::clicked, this, &ModelReadResultView::RequestRows);
    connect(m_cancel, &QPushButton::clicked, this, &ModelReadResultView::CancelRequested);
    connect(m_previous, &QPushButton::clicked, this, [this] { --m_page; Render(); });
    connect(m_next, &QPushButton::clicked, this, [this] { ++m_page; Render(); });
    connect(m_save, &QPushButton::clicked, this, [this] { Export(false); });
    connect(m_saveCsv, &QPushButton::clicked, this, [this] { Export(true); });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &ModelReadResultView::InspectSelection);
    connect(&m_filter, &QFutureWatcher<QVector<int>>::finished, this, [this] {
        m_filterActive = false;
        m_filterCancel.reset();
        if (m_epoch == m_filterEpoch) {
            m_filterPending = false;
            m_rows = m_filter.result();
            if (isVisible())
                Render();
        } else {
            StartFilter();
        }
    });
    connect(&m_export, &QFutureWatcher<QString>::finished, this, [this] {
        m_exportActive = false;
        const auto reason = m_export.result();
        m_exportNotice->setText(reason.isEmpty() ? UiText("读取报告已保存。")
            : reason == "destination-exists" ? UiText("目标文件已存在。") : UiText("读取报告保存失败。"));
        m_exportNotice->show();
        m_save->setEnabled(bool(m_evidence.model) && !m_reading);
        m_saveCsv->setEnabled(m_save->isEnabled());
    });
    Retranslate();
    Render();
}

const OnlineCategoryResult* ModelReadResultView::Category() const
{
    return m_evidence.model ? &m_evidence.model->categories[m_categories->currentIndex()] : nullptr;
}

void ModelReadResultView::SetEvidence(const ModelReadConnectionEvidence& evidence)
{
    if (m_evidence.model == evidence.model)
        return;
    m_evidence = evidence;
    m_exportNotice->hide();
    RequestRows();
}

void ModelReadResultView::SetActivity(bool reading, bool canCancel, const QString& message)
{
    if (m_reading == reading && m_canCancel == canCancel && m_activity == message)
        return;
    m_reading = reading;
    m_canCancel = canCancel;
    m_activity = message;
    Render();
}

void ModelReadResultView::RequestRows()
{
    ++m_epoch;
    m_page = 0;
    m_rows.clear();
    m_filterPending = bool(m_evidence.model);
    if (m_filterCancel)
        m_filterCancel->store(true);
    StartFilter();
    Render();
}

void ModelReadResultView::StartFilter()
{
    const auto snapshot = m_evidence.model;
    if (m_filterActive || !m_filterPending || !snapshot || !isVisible())
        return;
    const auto category = m_categories->currentIndex();
    const auto query = m_find->text().trimmed();
    m_filterEpoch = m_epoch;
    m_filterActive = true;
    m_filterCancel = std::make_shared<std::atomic_bool>(false);
    m_filter.setFuture(QtConcurrent::run([snapshot, category, query, canceled = m_filterCancel] {
        const auto& bucket = snapshot->categories[category];
        QVector<int> rows;
        rows.reserve(bucket.records.size() + bucket.issues.size());
        const auto match = [&query](const QString& value) { return value.contains(query, Qt::CaseInsensitive); };
        for (int i = 0; i < bucket.records.size() && !canceled->load(); ++i) {
            const auto& row = bucket.records[i];
            if (query.isEmpty() || match(row.domain + '/' + row.item) || match(row.fc) || match(row.type)
                || (row.memberOrdinal > 0 && match(MemberReference(row))))
                rows.append(i);
        }
        for (int i = 0; i < bucket.issues.size() && !canceled->load(); ++i) {
            const auto& issue = bucket.issues[i];
            if (query.isEmpty() || match(issue.domain + '/' + issue.item) || match(issue.service))
                rows.append(-1 - i);
        }
        return rows;
    }));
}

void ModelReadResultView::Render()
{
    const auto* bucket = Category();
    if (bucket) {
        const auto& endpoint = m_evidence.endpoint;
        m_summary->setText(QStringLiteral("%1:%2 · %3 · %4\n%5")
            .arg(endpoint.target).arg(endpoint.port).arg(StatusText(m_evidence.model->status))
            .arg(DisplayDateTime(m_evidence.finishedUtc))
            .arg(UiText("本分类 %1 · %2 条记录").arg(StatusText(bucket->status)).arg(bucket->records.size())));
    } else {
        m_summary->setText(m_activity.isEmpty() ? UiText("暂无在线读取结果。") : m_activity);
    }

    const QSignalBlocker tableBlock(m_table);
    const int first = m_page * PageSize;
    const int count = qMax(0, qMin(PageSize, int(m_rows.size()) - first));
    m_table->clearSelection();
    m_table->setRowCount(count);
    for (int row = 0; row < count; ++row) {
        const int index = m_rows[first + row];
        QStringList columns;
        if (index >= 0) {
            const auto& record = bucket->records[index];
            const auto key = record.memberOrdinal > 0 ? MemberReference(record) : record.item;
            columns = {record.domain, key, record.fc, record.type, StatusText(record.status)};
        } else {
            const auto& issue = bucket->issues[-1 - index];
            columns = {issue.domain, issue.item, {}, ServiceText(issue.service), StatusText(issue.status)};
        }
        for (int column = 0; column < columns.size(); ++column) {
            auto* item = new QTableWidgetItem(columns[column]);
            item->setData(SclTableInteraction::FullValueRole, columns[column]);
            m_table->setItem(row, column, item);
        }
    }
    m_find->setEnabled(bucket != nullptr);
    m_findButton->setEnabled(bucket != nullptr);
    m_previous->setEnabled(m_page > 0);
    m_next->setEnabled(first + count < m_rows.size());
    m_save->setEnabled(bucket && !m_exportActive && !m_reading);
    m_saveCsv->setEnabled(m_save->isEnabled());
    m_cancel->setEnabled(m_canCancel);
    m_pageLabel->setText(count ? UiText("第 %1–%2 条 · 共 %3 条").arg(first + 1).arg(first + count).arg(m_rows.size())
        : m_filterActive ? UiText("正在筛选") : UiText("没有匹配记录"));
    InspectSelection();
}

void ModelReadResultView::InspectSelection()
{
    const auto* bucket = Category();
    const auto selection = m_table->selectionModel()->selectedRows();
    if (!bucket || selection.isEmpty()) {
        const auto details = m_evidence.model
            ? UiText("已关闭关联 · %1 次查询 · %2 个目录页").arg(m_evidence.model->requests).arg(m_evidence.model->pages)
            : QString();
        emit Detail(UiText("在线读取结果"), m_summary->text(), details);
        return;
    }
    const int index = m_rows.value(m_page * PageSize + selection.constFirst().row());
    if (index < 0) {
        const auto& issue = bucket->issues[-1 - index];
        const auto error = issue.serviceError >= 0 ? QStringLiteral("\nMmsError = %1").arg(issue.serviceError) : QString();
        emit Detail(ServiceText(issue.service), issue.domain + '/' + issue.item, StatusText(issue.status) + error);
        return;
    }
    const auto& record = bucket->records[index];
    const auto identity = record.domain + (record.item.isEmpty() ? QString() : '/' + record.item);
    QStringList properties;
    if (record.memberOrdinal > 0)
        properties.append(MemberReference(record));
    if (!record.fc.isEmpty())
        properties.append("FC = " + record.fc);
    if (!record.type.isEmpty())
        properties.append(record.typeSize < 0 ? record.type : QStringLiteral("%1 (%2)").arg(record.type).arg(record.typeSize));
    for (const auto& field : record.fields) {
        auto name = field.name;
        auto value = field.value;
        if (OnlineCategory(m_categories->currentIndex()) == OnlineCategory::Goose && name == "GoID")
            name = UiText("GOOSE 标识（appID / goID）") + " [GoID]";
        if (name.endsWith("$APPID", Qt::CaseInsensitive)) {
            bool ok = false;
            const auto appid = value.toUInt(&ok);
            if (ok)
                value = "0x" + QString("%1").arg(appid, 4, 16, QChar('0')).toUpper();
            name = UiText("网络 APPID（十六进制）") + " [" + name + ']';
        }
        if (field.status != OnlineStatus::Available)
            value = StatusText(field.status) + (field.accessError >= 0
                ? QStringLiteral(" (%1)").arg(field.accessError) : QString());
        properties.append(name + " = " + value);
    }
    emit Detail(identity, properties.join('\n'), StatusText(record.status) + '\n' + ServiceText(record.service)
        + (record.serviceError >= 0 ? QStringLiteral("\nMmsError = %1").arg(record.serviceError) : QString())
        + '\n' + DisplayDateTime(record.observedUtc.isValid() ? record.observedUtc : m_evidence.model->sampledUtc));
}

void ModelReadResultView::Retranslate()
{
    for (int i = 0; i < int(OnlineCategory::Count); ++i)
        m_categories->setTabText(i, UiText(Titles[i]));
    m_find->setPlaceholderText(UiText("筛选当前分类的引用或类型"));
    m_findButton->setText(UiText("筛选"));
    m_cancel->setText(UiText("取消读取"));
    m_previous->setText(UiText("上一页"));
    m_next->setText(UiText("下一页"));
    m_save->setText(UiText("导出读取报告"));
    m_saveCsv->setText(UiText("导出本类 CSV"));
    m_table->setHorizontalHeaderLabels({UiText("MMS 域"), UiText("对象或成员"), "FC", UiText("MMS 类型"), UiText("读取状态")});
}

void ModelReadResultView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        const auto selected = m_table->selectionModel()->selectedRows();
        Retranslate();
        Render();
        if (!selected.isEmpty())
            m_table->selectRow(selected.constFirst().row());
    }
}

void ModelReadResultView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_filterPending)
        StartFilter();
}

void ModelReadResultView::hideEvent(QHideEvent* event)
{
    if (m_filterCancel) {
        ++m_epoch;
        m_filterCancel->store(true);
    }
    QWidget::hideEvent(event);
}

void ModelReadResultView::Export(bool csv)
{
    const auto evidence = m_evidence;
    if (!evidence.model || m_exportActive)
        return;
    const auto category = OnlineCategory(m_categories->currentIndex());
    const QString suffix = csv ? ".csv" : ".json";
    const auto title = csv ? UiText("导出本类 CSV") : UiText("导出读取报告");
    const auto name = csv ? QStringLiteral("Online.%1.csv").arg(QString::fromLatin1(OnlineCategoryKey(category)))
        : QStringLiteral("Online.ModelRead.json");
    auto path = QFileDialog::getSaveFileName(this, title,
        QDir(UiOption("storage.exportDirectory").toString()).filePath(name),
        csv ? "CSV (*.csv)" : "JSON (*.json)", nullptr, QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += suffix;
    m_exportActive = true;
    m_save->setEnabled(false);
    m_saveCsv->setEnabled(false);
    m_exportNotice->hide();
    m_export.setFuture(QtConcurrent::run([evidence, path, csv, category] {
        return csv ? ModelReadConnectionService::ExportCategoryCsv(evidence, category, path)
            : ModelReadConnectionService::ExportReadingReport(evidence, path);
    }));
}

} // namespace iec61850sim
