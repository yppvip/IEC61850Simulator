#include "UiLiveTranslations.hpp"
#include "UiText.hpp"
#include <QApplication>
#include <QLabel>
#include <QAbstractButton>
#include <QLineEdit>
#include <QComboBox>
#include <QTabBar>
#include <QAction>
#include <QMenu>
#include <QTextBrowser>
#include <QScrollBar>
#include <QListWidget>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QSignalBlocker>
#include <QPointer>
#include <QEvent>
#include <QTableWidget>
#include <QHeaderView>
namespace iec61850sim {
UiLiveTranslations::UiLiveTranslations(QObject* parent):QObject(parent){qApp->installEventFilter(this);}
void UiLiveTranslations::Apply(QWidget* widget){
    if(!widget||widget->windowType()==Qt::ToolTip)return;for(auto* p=widget;p;p=p->parentWidget())if(p->property("UiRawContent").toBool())return;
    const QSignalBlocker block(widget);const auto update=[&](const char* key){const auto old=widget->property(key).toString();const auto translated=UiHuman(old);if(translated!=old)widget->setProperty(key,translated);};
    for(const auto* property:{"windowTitle","toolTip","statusTip","whatsThis","accessibleName","accessibleDescription"})update(property);
    if(auto* label=qobject_cast<QLabel*>(widget)){const bool identity=label->objectName().contains("Identity")&&!label->text().startsWith("请选择")&&!label->text().startsWith("Select");if(!identity&&!label->property("UiRawValue").toBool()){const auto old=label->text();const auto translated=label->textFormat()==Qt::RichText?UiHumanMarkup(old):UiHuman(old);if(old!=translated)label->setText(translated);}}
    else if(auto* button=qobject_cast<QAbstractButton*>(widget)){const auto text=UiHuman(button->text());if(text!=button->text())button->setText(text);}
    else if(auto* line=qobject_cast<QLineEdit*>(widget))line->setPlaceholderText(UiHuman(line->placeholderText()));
    else if(auto* combo=qobject_cast<QComboBox*>(widget)){if(!combo->property("UiRawChoices").toBool())for(int i=0;i<combo->count();++i){const auto role=combo->itemData(i);if(role.metaType().id()==QMetaType::QUuid)continue;bool node=false;const auto nodeId=role.toInt(&node);if(node&&nodeId>=0&&(combo->objectName().contains("Ied",Qt::CaseInsensitive)||combo->objectName()=="SclBrowseScope"))continue;const auto text=UiHuman(combo->itemText(i));if(text!=combo->itemText(i))combo->setItemText(i,text);}}
    else if(auto* tabs=qobject_cast<QTabBar*>(widget))for(int i=0;i<tabs->count();++i){const auto text=UiHuman(tabs->tabText(i));if(text!=tabs->tabText(i))tabs->setTabText(i,text);}
    else if(auto* browser=qobject_cast<QTextBrowser*>(widget)){if(browser->property("UiHumanDocument").toBool()){const auto html=browser->property("UiAuthoredHtml").toString();const auto translated=UiHumanMarkup(html);if(translated!=browser->property("UiRenderedHtml").toString()){const auto scroll=browser->verticalScrollBar()->value();browser->setProperty("UiRenderedHtml",translated);browser->setHtml(translated);browser->verticalScrollBar()->setValue(scroll);}}}
    if(auto* tree=qobject_cast<QTreeWidget*>(widget)){if(tree->objectName()=="SclTaskTree"){QTreeWidgetItemIterator it(tree);while(*it){(*it)->setText(0,UiHuman((*it)->text(0)));++it;}}}
    for(auto* action:widget->actions()){const QSignalBlocker actionBlock(action);const auto text=UiHuman(action->text());if(text!=action->text())action->setText(text);action->setToolTip(UiHuman(action->toolTip()));}
}
void UiLiveTranslations::ApplyAll(){if(m_applying)return;m_applying=true;QVector<QPointer<QWidget>> widgets;for(auto* widget:QApplication::allWidgets())widgets.append(widget);for(const auto& widget:widgets)if(widget){Apply(widget);if(auto* table=qobject_cast<QTableWidget*>(widget.data()))for(int c=0;c<table->columnCount();++c)if(auto* item=table->horizontalHeaderItem(c))item->setText(UiTimeCaption(UiHuman(item->text())));if(auto* tree=qobject_cast<QTreeWidget*>(widget.data()))for(int c=0;c<tree->columnCount();++c)tree->headerItem()->setText(c,UiHuman(tree->headerItem()->text(c)));if(auto* view=qobject_cast<QAbstractItemView*>(widget.data()))view->viewport()->update();}m_applying=false;}
bool UiLiveTranslations::eventFilter(QObject* object,QEvent* event){if(!m_applying&&(event->type()==QEvent::Polish||event->type()==QEvent::Show||event->type()==QEvent::Paint||event->type()==QEvent::LayoutRequest)){if(auto* widget=qobject_cast<QWidget*>(object)){m_applying=true;Apply(widget);m_applying=false;}}return false;}
}
