#include <QApplication>
#include "mainwindow.h"
#include "DataFormat.h"
#include "AdcMapConfig.h"
#include "ConfigSelectorDialog.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    std::string exeDir = QCoreApplication::applicationDirPath().toStdString();
    std::string cfgRoot = AdcMapConfig::findConfigsDir(exeDir);
    if (cfgRoot.empty())
    {
        QString newDir = QDir(QString::fromStdString(exeDir)).absoluteFilePath("../configs");
        QDir().mkpath(newDir);
        cfgRoot = newDir.toStdString();
    }

    QString name;
    if (argc > 1)
        name = QString::fromLocal8Bit(argv[1]);
    else
    {
        ConfigSelectorDialog dlg(QString::fromStdString(cfgRoot));
        if (dlg.exec() != QDialog::Accepted)
            return 0;
        name = dlg.selected();
    }

    QString cfgDir;
    if (!name.isEmpty())
    {
        cfgDir = QString::fromStdString(
            AdcMapConfig::ensureConfigDir(cfgRoot, name.toStdString()));

        std::string per = (cfgDir + "/adcmap.json").toStdString();
        std::string glb = cfgRoot + "/adcmap.json";

        std::map<uint32_t, int16_t> m;
        if (QFileInfo::exists(QString::fromStdString(per)))
            m = AdcMapConfig::load(per);
        if (m.empty() && QFileInfo::exists(QString::fromStdString(glb)))
            m = AdcMapConfig::load(glb);
        if (!m.empty())
            DataFormat::adcmap = m;
    }
    else
    {
        std::string glb = cfgRoot + "/adcmap.json";
        if (QFileInfo::exists(QString::fromStdString(glb)))
        {
            auto m = AdcMapConfig::load(glb);
            if (!m.empty())
                DataFormat::adcmap = m;
        }
    }

    MainWindow w;
    w.setStartupConfigDir(cfgDir);
    w.show();
    return a.exec();
}