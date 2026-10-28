#include "mainwindow.h"

#include "iniconfig.h"
#include "plugininterface.h"
#include "pluginmessagebus.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLibrary>
#include <QMouseEvent>
#include <QPainter>
#include <QPluginLoader>
#include <QPushButton>
#include <QPixmap>
#include <QSettings>
#include <QVBoxLayout>
#include <QWidget>

namespace
{
QString pluginLibraryStem(const QFileInfo &fi)
{
    QString base = fi.completeBaseName();
    if (base.startsWith(QLatin1String("lib")) && base.size() > 3)
        base = base.mid(3);
    return base;
}

bool isPluginEnabledFlag(const QString &raw)
{
    const QString value = raw.trimmed();
    bool ok = false;
    const int number = value.toInt(&ok);
    if (ok)
        return number != 0;
    const QString lower = value.toLower();
    return lower == QLatin1String("true") || lower == QLatin1String("yes") || lower == QLatin1String("on");
}

QIcon titleBarIcon(bool close)
{
    // 用图形绘制窗口按钮，避免不同系统字体缺失导致“最小化/关闭”显示乱码。
    QPixmap pixmap(32, 32);
    pixmap.setDevicePixelRatio(2.0);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(QStringLiteral("#cbd5e1")), 1.8, Qt::SolidLine, Qt::RoundCap));
    if (close)
    {
        painter.drawLine(QPointF(4.5, 4.5), QPointF(11.5, 11.5));
        painter.drawLine(QPointF(11.5, 4.5), QPointF(4.5, 11.5));
    }
    else
    {
        painter.drawLine(QPointF(3.5, 8.0), QPointF(12.5, 8.0));
    }
    painter.end();
    return QIcon(pixmap);
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), m_bus(new PluginMessageBus(this))
{
    setWindowTitle(QString::fromUtf8(u8"卫星控制与 AI 助手"));
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    setupFramelessUi();
    loadPlugins();
}

MainWindow::~MainWindow()
{
    // GisServerPlugin 的析构函数负责销毁它创建的窗口。
    qDeleteAll(m_loaders);
    m_loaders.clear();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings settings(QStringLiteral("MyCompany"), QStringLiteral("MyApp"));
    settings.setValue(QStringLiteral("main/geometry"), saveGeometry());
    QMainWindow::closeEvent(event);
}

void MainWindow::setupFramelessUi()
{
    auto *central = new QWidget(this);
    central->setStyleSheet("background: #0a0f1e;");
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_titleBar = new QWidget(central);
    m_titleBar->setObjectName(QStringLiteral("systemTitleBar"));
    m_titleBar->setFixedHeight(32);
    auto *titleLayout = new QHBoxLayout(m_titleBar);
    titleLayout->setContentsMargins(12, 0, 6, 0);
    titleLayout->setSpacing(6);

    auto *title = new QLabel(windowTitle(), m_titleBar);
    title->setObjectName(QStringLiteral("systemTitleLabel"));
    titleLayout->addWidget(title, 1);

    auto *minimizeButton = new QPushButton(m_titleBar);
    minimizeButton->setObjectName(QStringLiteral("btnTitleMin"));
    minimizeButton->setFixedSize(28, 24);
    minimizeButton->setIcon(titleBarIcon(false));
    minimizeButton->setIconSize(QSize(16, 16));
    minimizeButton->setToolTip(QStringLiteral("最小化"));
    minimizeButton->setAccessibleName(QStringLiteral("最小化窗口"));
    connect(minimizeButton, &QPushButton::clicked, this, &QMainWindow::showMinimized);
    titleLayout->addWidget(minimizeButton);

    auto *closeButton = new QPushButton(m_titleBar);
    closeButton->setObjectName(QStringLiteral("btnTitleClose"));
    closeButton->setFixedSize(28, 24);
    closeButton->setIcon(titleBarIcon(true));
    closeButton->setIconSize(QSize(16, 16));
    closeButton->setToolTip(QStringLiteral("关闭"));
    closeButton->setAccessibleName(QStringLiteral("关闭窗口"));
    connect(closeButton, &QPushButton::clicked, this, &QMainWindow::close);
    titleLayout->addWidget(closeButton);
    root->addWidget(m_titleBar);

    m_pluginLayout = new QVBoxLayout();
    m_pluginLayout->setContentsMargins(0, 0, 0, 0);
    m_pluginLayout->setSpacing(0);
    root->addLayout(m_pluginLayout, 1);
    setCentralWidget(central);
}

void MainWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_titleBar && m_titleBar->geometry().contains(event->pos()))
    {
        m_dragging = true;
        m_dragOffset = event->globalPos() - frameGeometry().topLeft();
        event->accept();
        return;
    }
    QMainWindow::mousePressEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging && (event->buttons() & Qt::LeftButton))
    {
        move(event->globalPos() - m_dragOffset);
        event->accept();
        return;
    }
    QMainWindow::mouseMoveEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_dragging)
    {
        m_dragging = false;
        event->accept();
        return;
    }
    QMainWindow::mouseReleaseEvent(event);
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
}

void MainWindow::loadPlugins()
{
    const QString root = QCoreApplication::applicationDirPath();
    QDir dir(root + QStringLiteral("/plugins"));
    qDebug() << "Plugin scan: appDir=" << root << "pluginsDir=" << dir.absolutePath() << "exists=" << dir.exists();

    // 仅加载 GisServer。即使旧版本部署目录还留有其他插件 DLL，也不会进入界面。
    const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    IniConfig &ini = IniConfig::instance();
    for (const QFileInfo &fi : files)
    {
        const QString abs = fi.absoluteFilePath();
        if (!QLibrary::isLibrary(abs) || pluginLibraryStem(fi) != QStringLiteral("GisServer"))
            continue;

        const QString flag = ini.readValue("PluginConfig", QStringLiteral("GisServer"), QStringLiteral("1"));
        if (!isPluginEnabledFlag(flag))
        {
            qWarning() << "GisServer disabled by INI:" << flag;
            break;
        }

        auto *loader = new QPluginLoader(abs, this);
        if (!loader->load())
        {
            qWarning() << "QPluginLoader failed:" << fi.fileName() << loader->errorString();
            delete loader;
            continue;
        }

        auto *iface = qobject_cast<PluginInterface *>(loader->instance());
        if (!iface || iface->pluginId() != QStringLiteral("com.rtgis.GisServer"))
        {
            qWarning() << fi.fileName() << "does not export the GisServer interface";
            loader->unload();
            delete loader;
            continue;
        }

        iface->attachMessageBus(m_bus);
        QWidget *page = iface->createWidget(this);
        if (!page)
        {
            qWarning() << "GisServer returned null widget";
            loader->unload();
            delete loader;
            continue;
        }

        m_pluginLayout->addWidget(page, 1);
        m_loaders.append(loader);
        qDebug() << "成功加载" << iface->pluginTitle();
        return;
    }

    auto *errorLabel = new QLabel(QStringLiteral("态势地球插件 GisServer 加载失败，请检查 plugins/GisServer.dll 和日志。"), this);
    errorLabel->setAlignment(Qt::AlignCenter);
    errorLabel->setStyleSheet(QStringLiteral("color:#f1f5f9;font-size:18px;"));
    m_pluginLayout->addWidget(errorLabel, 1);
}
