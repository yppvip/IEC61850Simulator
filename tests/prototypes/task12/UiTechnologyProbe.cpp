// Isolated T12.0 experiments. No production registration, Redis or protocol I/O.
#include "SclTableInteraction.hpp"
#include <AutoHideDockContainer.h>
#include <DockAreaWidget.h>
#include <DockManager.h>
#include <DockWidget.h>
#include <FloatingDockContainer.h>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QProxyStyle>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QStandardItemModel>
#include <QStyle>
#include <QStyleOptionTitleBar>
#include <QTableView>
#include <QTemporaryDir>
#include <QSettings>
#include <QVBoxLayout>
#include <QtTest>
#include <cmath>

namespace {
class ProbeStyle final : public QProxyStyle
{
public:
    ProbeStyle() : QProxyStyle("Fusion") {}
    void drawComplexControl(ComplexControl control, const QStyleOptionComplex* option,
        QPainter* painter, const QWidget* widget = nullptr) const override
    {
        if(control == CC_TitleBar && qstyleoption_cast<const QStyleOptionTitleBar*>(option)) {
            auto title=*qstyleoption_cast<const QStyleOptionTitleBar*>(option);
            title.palette.setColor(QPalette::Highlight,QColor("#1A2530"));
            title.palette.setColor(QPalette::HighlightedText,QColor("#E6EDF2"));
            QProxyStyle::drawComplexControl(control,&title,painter,widget);
        } else QProxyStyle::drawComplexControl(control,option,painter,widget);
    }
};
QString Output() { return qEnvironmentVariable("IEC61850_T120_OUTPUT"); }
void Capture(QWidget& widget, const QString& name)
{
    QVERIFY(!Output().isEmpty());
    QVERIFY(QDir().mkpath(Output()));
    QVERIFY(widget.grab().save(Output() + '/' + name + ".png"));
}
void Metric(const QString& name, const QJsonObject& value)
{
    QFile file(Output() + '/' + name + ".json");
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    QVERIFY(file.write(QJsonDocument(value).toJson()) > 0);
}
void Theme(QWidget& widget, bool dark)
{
    QPalette p;
    p.setColor(QPalette::Window, QColor(dark ? "#131C26" : "#F2F5F7"));
    p.setColor(QPalette::Base, QColor(dark ? "#0E1620" : "#FFFFFF"));
    p.setColor(QPalette::Text, QColor(dark ? "#E6EDF2" : "#1C2630"));
    p.setColor(QPalette::WindowText, p.color(QPalette::Text));
    p.setColor(QPalette::ButtonText, p.color(QPalette::Text));
    p.setColor(QPalette::Button, p.color(QPalette::Window));
    p.setColor(QPalette::Highlight, QColor(dark ? "#35C2E8" : "#0E85A8"));
    p.setColor(QPalette::HighlightedText, QColor(dark ? "#0B1219" : "#FFFFFF"));
    widget.setPalette(p);
    widget.setAutoFillBackground(true);
}
}

class UiTechnologyProbe final : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, m_settings.path());
        QApplication::setStyle(new ProbeStyle);
        QVERIFY(QDir().mkpath(Output()));
    }
    void AdsDrawer()
    {
        ads::CDockManager::setAutoHideConfigFlags(ads::CDockManager::DefaultAutoHideConfig);
        QMainWindow window;
        window.resize(1280, 800);
        auto* manager = new ads::CDockManager(&window);
        auto* central = new ads::CDockWidget(manager, "Business");
        auto* trigger = new QPushButton(QStringLiteral("打开检查器 / Open inspector"));
        central->setWidget(trigger);
        manager->setCentralWidget(central);
        auto* dock = new ads::CDockWidget(manager, "Inspector");
        auto* editor = new QLineEdit(QStringLiteral("Same inspector / 同一字段草稿"));
        dock->setWidget(editor);
        manager->addDockWidget(ads::RightDockWidgetArea, dock);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow();
        trigger->setFocus();
        QTRY_VERIFY(trigger->hasFocus());
        const QPointer<QWidget> identity = editor;
        dock->setAutoHide(true, ads::SideBarRight);
        auto* drawer = dock->autoHideDockContainer();
        QVERIFY(drawer);
        drawer->setSize(360);
        drawer->collapseView(false);
        editor->setFocus();
        QTRY_VERIFY(editor->hasFocus());
        QTRY_VERIFY(drawer->isVisible());
        QCOMPARE(dock->widget(), identity.data());
        QVERIFY(drawer->width() >= 280 && drawer->width() <= 520);
        const auto local = drawer->mapTo(manager, QPoint(0,0));
        QVERIFY(local.x() >= 0 && local.x() + drawer->width() <= manager->width());
        Capture(window, "ads-drawer-open");
        QTest::keyClick(editor, Qt::Key_Escape);
        QCoreApplication::processEvents();
        const bool nativeEscCollapsed = !drawer->isVisible();
        const bool nativeFocusRestored = trigger->hasFocus();
        // The module controller must own dismissal/focus, even when ADS hosts it.
        auto* escape = new QShortcut(QKeySequence(Qt::Key_Escape), &window);
        connect(escape, &QShortcut::activated, &window, [&] {
            drawer->collapseView(true);
            trigger->setFocus(Qt::ShortcutFocusReason);
        });
        drawer->collapseView(false);
        editor->setFocus();
        QTest::keyClick(editor, Qt::Key_Escape);
        QTRY_VERIFY(!drawer->isVisible());
        QTRY_VERIFY(trigger->hasFocus());
        Capture(window, "ads-drawer-dismissed");
        // Return the same object before persistence, then float and restore it.
        dock->setAutoHide(false);
        const auto state = manager->saveState(120);
        dock->setFloating();
        QTRY_VERIFY(dock->isFloating());
        QCOMPARE(dock->widget(), identity.data());
        auto* floating = dock->dockContainer()->floatingWidget();
        QVERIFY(floating);
        Capture(*floating, "ads-inspector-floating");
        QVERIFY(manager->restoreState(state, 120));
        QTRY_VERIFY(!dock->isFloating());
        QCOMPARE(editor->text(), QStringLiteral("Same inspector / 同一字段草稿"));
        Metric("ads", {{"nativeEscCollapsed", nativeEscCollapsed},
            {"nativeFocusRestored", nativeFocusRestored}, {"controllerEscFocusPassed", true},
            {"sameInspectorFloatRestore", true}, {"drawerWidth", 360}});
    }
    void MdiCanvas()
    {
        QWidget window;
        window.resize(1280, 800);
        Theme(window, true);
        auto* layout = new QVBoxLayout(&window);
        layout->addWidget(new QLabel("DEMO / FILE - canvas boundary"));
        auto* area = new QMdiArea;
        layout->addWidget(area);
        area->setBackground(QColor("#0B1219"));
        auto* content = new QLabel(QStringLiteral("DEMO · SIM\n本地演示数值 / Local synthetic value\n50.00 Hz"));
        Theme(*content, true);
        content->setAlignment(Qt::AlignCenter);
        auto* card = area->addSubWindow(content);
        card->setWindowTitle("DEMO · SIM | Frequency / 频率");
        card->resize(420, 220);
        card->setStyleSheet("QMdiSubWindow { background:#1A2530; color:#E6EDF2; border:1px solid #35C2E8; }");
        card->show();
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(card->parentWidget(), area->viewport());
        QVERIFY(!card->isWindow());
        QVERIFY(!QApplication::topLevelWidgets().contains(card));
        area->setActiveSubWindow(card);
        window.activateWindow();
        QCoreApplication::processEvents();
        Capture(window, "mdi-before-drag");
        const auto before = card->pos();
        QStyleOptionTitleBar title;
        title.initFrom(card); title.rect=card->rect(); title.titleBarFlags=card->windowFlags();
        const auto titleHeight=card->style()->pixelMetric(QStyle::PM_TitleBarHeight, &title, card);
        const QPoint start(card->width()/2,titleHeight/2);
        const QPoint end=start+QPoint(140,80);
        qInfo() << "MDI drag" << card->geometry() << titleHeight << start << card->windowFlags();
        QMouseEvent hover(QEvent::MouseMove, QPointF(start), QPointF(card->mapToGlobal(start)),
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(card, &hover);
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(start), QPointF(card->mapToGlobal(start)),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(card, &press);
        QMouseEvent move(QEvent::MouseMove, QPointF(end),
            QPointF(card->mapToGlobal(end)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(card, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(end), QPointF(card->mapToGlobal(end)),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(card, &release);
        QVERIFY(card->pos() != before);
        Capture(window, "mdi-moved-dark");
        card->showMaximized();
        QTRY_VERIFY(card->isMaximized());
        QVERIFY(area->viewport()->rect().contains(card->geometry()));
        Capture(window, "mdi-maximized-dark");
        card->showNormal();
        area->tileSubWindows();
        QVERIFY(area->viewport()->rect().contains(card->geometry()));
        card->showMinimized();
        QTRY_VERIFY(card->isMinimized());
        card->showNormal();
        Metric("mdi", {{"mouseMovePassed", true}, {"maximumInsideViewport", true},
            {"topLevel", card->isWindow()}, {"theme", "Fusion QProxyStyle title palette + palette/QSS; optical review separate"}});
    }
    void SmallIcons()
    {
        const QStringList names {"app", "module-scl-analysis", "module-model-read", "module-ied-sim",
            "module-monitor", "module-observe", "module-diagnostics", "module-settings", "module-help"};
        const qreal dpr = qApp->devicePixelRatio();
        for (const auto& theme : {QString("dark"), QString("light")}) {
            QImage sheet(QSize(740, 390) * dpr, QImage::Format_ARGB32_Premultiplied);
            sheet.setDevicePixelRatio(dpr);
            sheet.fill(QColor(theme == "dark" ? "#131C26" : "#F2F5F7"));
            QPainter painter(&sheet);
            painter.setPen(QColor(theme == "dark" ? "#E6EDF2" : "#1C2630"));
            for (int row=0; row<names.size(); ++row) {
                const auto pngPath = [&](int size) {
                    const auto path = QString(TASK12_ROOT) + "/design/supplements/task12-20261130/icons-supplement/"
                        + theme + "/png/" + QString::number(size) + '/' + names[row] + ".png";
                    return path;
                };
                painter.drawText(8, row*40+25, names[row]);
                int x=260;
                for (int size : {16,20,24,32}) {
                    // QIcon's automatic multi-size choice returned an undersized
                    // raster at fractional DPR. Resolve physical pixels explicitly.
                    const int pixels=qCeil(size*dpr);
                    int sourceSize=64;
                    for(int candidate : {16,20,24,32,64})
                        if(candidate>=pixels) {sourceSize=candidate; break;}
                    QVERIFY(QFile::exists(pngPath(sourceSize)));
                    auto pixmap=QPixmap(pngPath(sourceSize)).scaled(pixels,pixels,Qt::KeepAspectRatio,Qt::SmoothTransformation);
                    pixmap.setDevicePixelRatio(dpr);
                    QVERIFY(!pixmap.isNull());
                    QCOMPARE(pixmap.width(),pixels);
                    painter.drawPixmap(QPoint(x,row*40+4),pixmap);
                    x+=100;
                }
            }
            painter.end();
            QVERIFY(sheet.save(Output()+"/icons-"+theme+".png"));
        }
        Metric("icons", {{"devicePixelRatio",dpr},{"themes",2},{"iconsPerTheme",9},
            {"path","explicit physical-size local PNG resolver + DPR cache candidate; no SVG runtime dependency"}});
    }
    void FrozenRows()
    {
        QTableView view;
        view.resize(1000,640);
        QStandardItemModel model(80,3);
        model.setHorizontalHeaderLabels({"Identity / 身份", "Description / 完整描述", "FC"});
        for(int row=0;row<model.rowCount();++row) {
            model.setData(model.index(row,0),QString("DEMO_IED/LD0/MMXU1.PhV.phsA.cVal.mag.f #%1").arg(row));
            model.setData(model.index(row,1),QStringLiteral("完整描述应当换行且保持同一原始身份，不得固定行高裁切。 ").repeated(2+row%5));
            model.setData(model.index(row,2),"MX");
        }
        view.setModel(&model);
        view.setColumnWidth(0,260); view.setColumnWidth(1,420);
        iec61850sim::SclTableInteraction interaction(&view);
        interaction.SetModel(&model); interaction.SetEnabled(true);
        QTableView frozen(&view);
        frozen.setModel(&model);
        frozen.setSelectionModel(view.selectionModel());
        frozen.setItemDelegate(view.itemDelegate());
        frozen.setColumnHidden(1,true); frozen.setColumnHidden(2,true);
        frozen.setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        frozen.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        frozen.setFocusPolicy(Qt::NoFocus);
        // One measuring owner; mirror actual section sizes, never measure twice.
        connect(view.verticalHeader(), &QHeaderView::sectionResized, &frozen,
            [&](int row,int,int size){frozen.setRowHeight(row,size);});
        connect(view.verticalScrollBar(), &QScrollBar::valueChanged,
            frozen.verticalScrollBar(), &QScrollBar::setValue);
        frozen.setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        view.setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        const auto place=[&]{
            frozen.setColumnWidth(0,view.columnWidth(0));
            frozen.setGeometry(view.frameWidth(),view.frameWidth(),
                view.verticalHeader()->width()+view.columnWidth(0),view.viewport()->height()+view.horizontalHeader()->height());
            frozen.raise();
        };
        view.show(); frozen.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        place();
        const auto selected=model.index(2,1);
        view.setCurrentIndex(selected);
        const auto aligned=[&]{
            for(int row=0;row<model.rowCount();++row) {
                const auto rect=view.visualRect(model.index(row,0));
                if(!rect.intersects(view.viewport()->rect())) continue;
                // Alignment of two unmeasured default rows is insufficient.
                if(view.rowHeight(row)<=2*view.fontMetrics().height()) return false;
                if(view.rowHeight(row)!=frozen.rowHeight(row)) return false;
                if(rect.y()!=frozen.visualRect(model.index(row,0)).y()) return false;
            }
            return true;
        };
        QTRY_VERIFY(aligned());
        QVERIFY(view.rowHeight(2)>26);
        Capture(view,"frozen-wide");
        view.setColumnWidth(1,240);
        QFont font=view.font(); font.setPointSizeF(font.pointSizeF()+2); view.setFont(font); frozen.setFont(font);
        place();
        QTRY_VERIFY(aligned());
        view.scrollTo(model.index(25,1),QAbstractItemView::PositionAtTop);
        QTRY_VERIFY(aligned());
        Capture(view,"frozen-narrow-scrolled");
        QCOMPARE(frozen.currentIndex(),view.currentIndex());
        Metric("frozen",{{"actualInteractionReused",true},{"visibleRowsAligned",true},
            {"modelSelectionShared",true},{"sizingOwners",1},
            {"scope","bounded synthetic prototype; production input/menu/history integration pending"}});
    }
private:
    QTemporaryDir m_settings;
};
QTEST_MAIN(UiTechnologyProbe)
#include "UiTechnologyProbe.moc"
