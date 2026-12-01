#include "UiIcons.hpp"
#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPixmapCache>
#include <QVariant>
#include <QtMath>

void InitializeUiResources()
{
    static const bool registered=[] { Q_INIT_RESOURCE(Ui); return true; }();
    Q_UNUSED(registered);
}
namespace iec61850sim {
namespace {
class IconEngine final : public QIconEngine
{
public:
    explicit IconEngine(QString name):m_name(std::move(name)) {}
    QIconEngine* clone() const override { return new IconEngine(m_name); }
    QString key() const override { return "IEC61850UiIcon"; }
    bool isNull() override { return false; }
    QPixmap pixmap(const QSize& size,QIcon::Mode mode,QIcon::State state) override { return scaledPixmap(size,mode,state,1); }
    QPixmap scaledPixmap(const QSize& size,QIcon::Mode mode,QIcon::State,qreal dpr) override
    {
        const QString theme=qApp->property("UiTheme").toString()=="light" ? "light" : "dark";
        const int pixels=qMax(1,qCeil(qMax(size.width(),size.height())*dpr));
        const auto cacheKey=QString("iec-ui/%1/%2/%3/%4/%5").arg(theme,m_name).arg(pixels).arg(dpr).arg(int(mode));
        QPixmap result;
        if(QPixmapCache::find(cacheKey,&result)) return result;
        int source=64;
        for(int candidate : {16,20,24,32,64}) if(candidate>=pixels) {source=candidate;break;}
        QPixmap original(QString(":/ui/icons/%1/%2/%3.png").arg(theme).arg(source).arg(m_name));
        if(original.isNull()) return {};
        result=original.scaled(QSize(qCeil(size.width()*dpr),qCeil(size.height()*dpr)),Qt::KeepAspectRatio,Qt::SmoothTransformation);
        result.setDevicePixelRatio(dpr);
        if(mode==QIcon::Disabled) {
            QPixmap faded(result.size()); faded.setDevicePixelRatio(dpr); faded.fill(Qt::transparent);
            QPainter painter(&faded); painter.setOpacity(0.45); painter.drawPixmap(0,0,result); painter.end(); result=faded;
        }
        QPixmapCache::insert(cacheKey,result); return result;
    }
    void paint(QPainter* painter,const QRect& rect,QIcon::Mode mode,QIcon::State state) override
    {
        const auto image=scaledPixmap(rect.size(),mode,state,painter->device()->devicePixelRatioF());
        painter->drawPixmap(rect.topLeft(),image);
    }
private:
    QString m_name;
};
}
QIcon UiIcon(const QString& name) { InitializeUiResources(); return QIcon(new IconEngine(name)); }
}
