#include "mainwindow.h"
#include <QCheckBox>
#include "./ui_mainwindow.h"
#include "qcustomplot.h"
#include <qnamespace.h>
#include <QStringList>
#include "DataFileReader.h"
#include "thread"
#include "FourierFilter.h"
#include "DischargeFitter.h"
#include "SaturatedDischargeFitter.h"
#include <QScrollArea>
#include "HistogramWindow.h"
#include "EventFilterWidget.h"
#include <QFileDialog>
#include <QInputDialog>
#include <QIntValidator>
#include <QFormLayout>
#include <QDialogButtonBox>
#include "AdcMapConfig.h"
#include <QMessageBox>
#include <QCoreApplication>
#include <QDir>
#include "ConfigSelectorDialog.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow), p(8)
{
    ui->setupUi(this);

    ui->LeftBoundaryLabel->setStyleSheet("QLabel { color : green; }");
    ui->RightBoundaryLabel->setStyleSheet("QLabel { color : red; }");

    customPlot = ui->customPlot;
    FileNameLabel = ui->FileNameLabel;
    coordinateLabel = ui->coordinateLabel;
    LeftBoundaryEdit = ui->LeftBoundaryEdit;
    RightBoundaryEdit = ui->RightBoundaryEdit;
    BranchName = ui->BranchName;
    channelSpinBox = ui->channelSpinBox;
    eventSpinBox = ui->eventSpinBox;
    FrequencySpinBox = ui->FrequencySpinBox;
    ThreadsSpinBox = ui->ThreadsSpinBox;
    ThreadsSpinBox->setValue((int32_t)p.size());
    WriteMode = "Single";

    setupGraph();
    connect(ui->MultiplePeaksCheckBox, &QCheckBox::stateChanged, this, &MainWindow::on_MultiplePeaksCheckBox_stateChanged);

    connect(customPlot, &QCustomPlot::mouseMove, this, &MainWindow::onMouseMove);
    connect(customPlot, &QCustomPlot::mouseDoubleClick, this, &MainWindow::onPlotDoubleClick);
    for (int i = 0; i < static_cast<int>(DataFormat::adcmap.size()) * 64; i++)
        channels[i] = new ConfigManager(i, "channel_" + to_string(i + 1), 0.0, 2048., 1, 1, 1, 0, 0, 0);

    // Ограничиваем спинбокс реально существующими id
    if (!channels.empty())
    {
        QSignalBlocker blocker(channelSpinBox);
        channelSpinBox->setRange(channels.begin()->first, channels.rbegin()->first);
        channelSpinBox->setValue(currChannel);
    }

    LeftBoundaryEdit->setText(QString("%1").arg(xLeftBoundary));
    RightBoundaryEdit->setText(QString("%1").arg(xRightBoundary));
    if (ConfigManager *c = channel(currChannel))
        BranchName->setText(QString::fromStdString(c->name));

    customLayer = new QCPLayer(customPlot, "CustomLayer");
    customPlot->addLayer("CustomLayer", customPlot->layer("main"), QCustomPlot::LayerInsertMode::limAbove);

    lineLeft = new QCPItemLine(customPlot);
    lineLeft->setLayer("CustomLayer");
    lineLeft->setPen(QPen(Qt::green, 4));
    lineLeft->setClipAxisRect(customPlot->axisRect());
    lineLeft->setClipToAxisRect(true);
    lineLeft->start->setType(QCPItemPosition::ptPlotCoords);
    lineLeft->end->setType(QCPItemPosition::ptPlotCoords);
    lineLeft->start->setCoords(xLeftBoundary, -70000);
    lineLeft->end->setCoords(xLeftBoundary, 70000);

    lineRight = new QCPItemLine(customPlot);
    lineRight->setLayer("CustomLayer");
    lineRight->setPen(QPen(Qt::red, 4));
    lineRight->setClipAxisRect(customPlot->axisRect());
    lineRight->setClipToAxisRect(true);
    lineRight->start->setType(QCPItemPosition::ptPlotCoords);
    lineRight->end->setType(QCPItemPosition::ptPlotCoords);
    lineRight->start->setCoords(xRightBoundary, -70000);
    lineRight->end->setCoords(xRightBoundary, 70000);

    lineSmartScopeLeft = new QCPItemLine(customPlot);
    lineSmartScopeLeft->setLayer("CustomLayer");
    lineSmartScopeLeft->setPen(QPen(Qt::gray, 2, Qt::DashLine));
    lineSmartScopeLeft->setVisible(false);
    lineSmartScopeLeft->setClipAxisRect(customPlot->axisRect());
    lineSmartScopeLeft->setClipToAxisRect(true);
    lineSmartScopeLeft->start->setType(QCPItemPosition::ptPlotCoords);
    lineSmartScopeLeft->end->setType(QCPItemPosition::ptPlotCoords);

    lineSmartScopeRight = new QCPItemLine(customPlot);
    lineSmartScopeRight->setLayer("CustomLayer");
    lineSmartScopeRight->setPen(QPen(Qt::gray, 2, Qt::DashLine));
    lineSmartScopeRight->setVisible(false);
    lineSmartScopeRight->setClipAxisRect(customPlot->axisRect());
    lineSmartScopeRight->setClipToAxisRect(true);
    lineSmartScopeRight->start->setType(QCPItemPosition::ptPlotCoords);
    lineSmartScopeRight->end->setType(QCPItemPosition::ptPlotCoords);

    action_UseSpline = ui->action_Use_Spline;
    action_UseSmartScope = ui->action_Use_Smart_Boarders;
    action_Signal_is_Negative = ui->action_Signal_is_Negative;
    action_Show_Fourier_Transform = ui->action_Show_Fourier_Transform;
    action_Show_Filtered = ui->action_Show_Filtered;
    action_Use_Fourier_Filtering = ui->action_Use_Fourier_Filtering;
    action_Event_Filter = ui->action_Event_Filter;
    actionSavePng = ui->actionSavePng;
    actionSaveJpeg = ui->actionSaveJpeg;
    actionSavePdf = ui->actionSavePdf;
    action_Fit_Peaks = ui->action_Fit_Peaks;
    action_Restore_Clipped_Events = ui->action_Restore_Clipped_Events;
    action_Show_Histogram = ui->action_Show_Histogram;
    action_Show_Prony_Fit = ui->action_Show_Prony_Fit;
    maxReadoutEvents = -1;

    connect(actionSavePng, &QAction::triggered, this, &MainWindow::savePlotAsPng);
    connect(actionSaveJpeg, &QAction::triggered, this, &MainWindow::savePlotAsJpeg);
    connect(actionSavePdf, &QAction::triggered, this, &MainWindow::savePlotAsPdf);

    connect(action_UseSmartScope, &QAction::toggled, this, [this](bool checked)
            {
        if (!checked) {
            clearSmartScopeLines();
        } else if (DFR.FileIsSet == 1 && currEvent < DFR.GetTotalEvents() && currEvent >= 0) {
            UpdateGraph();
        } });
    connect(LeftBoundaryEdit, &QLineEdit::textChanged, [=](QString obj)
            { xLeftBoundary = obj.toInt(); ReDrawBoundaries(); });
    connect(RightBoundaryEdit, &QLineEdit::textChanged, [=](QString obj)
            { xRightBoundary = obj.toInt(); ReDrawBoundaries(); });

    connect(action_Show_Histogram, &QAction::triggered, this, &MainWindow::on_action_Show_Histogram_triggered);

    connect(action_Show_Prony_Fit, &QAction::toggled, this, [this](bool checked)
            {
            if (checked) 
            {
                action_Show_Filtered->setChecked(false);
                action_Show_Fourier_Transform->setChecked(false);
                
                if (DFR.FileIsSet == 1 && currEvent < DFR.GetTotalEvents() && currEvent >= 0)
                {
                    UpdateGraph();
                }
            } });

    connect(action_Show_Filtered, &QAction::toggled, this, [this](bool checked)
            {
            if (checked) 
            {
                action_Show_Prony_Fit->setChecked(false);
                if (DFR.FileIsSet == 1 && currEvent < DFR.GetTotalEvents() && currEvent >= 0)
                {
                    UpdateGraph();
                }
            } });

    connect(action_Show_Fourier_Transform, &QAction::toggled, this, [this](bool checked)
            {
            if (checked) 
            {
                action_Show_Prony_Fit->setChecked(false);
                action_Show_Filtered->setChecked(false);
                if (DFR.FileIsSet == 1 && currEvent < DFR.GetTotalEvents() && currEvent >= 0)
                {
                    UpdateGraph();
                }
            } });

    if (!action_Event_Filter)
    {
        qDebug() << "ERROR: action_Event_Filter not found in UI!";
        action_Event_Filter = new QAction("&Event Filter", this);
        ui->menuGraphics->addAction(action_Event_Filter);
    }

    connect(action_Event_Filter, &QAction::triggered,
            this, &MainWindow::on_action_Event_Filter_triggered);

    m_histogramWindow = nullptr;
    m_eventFilterWidget = nullptr;

    if (!m_startupConfigDir.isEmpty())
    {
        std::string cfgFile = (m_startupConfigDir + "/config.json").toStdString();
        if (QFileInfo::exists(QString::fromStdString(cfgFile)))
        {
            if (!ConfigManager::loadMapSelective(cfgFile, channels))
                QMessageBox::warning(this, "Startup Config",
                                     "Failed to load config.json — using defaults.");
            applyChannelSettingsToUI(currChannel);
        }

        std::string mapFile = (m_startupConfigDir + "/adcmap.json").toStdString();
        if (QFileInfo::exists(QString::fromStdString(mapFile)))
        {
            auto loaded = AdcMapConfig::load(mapFile);
            if (!loaded.empty())
                DataFormat::adcmap = loaded;
        }
    }
}

void MainWindow::setupGraph()
{
    size = 350;

    QVector<double> x(size);
    QVector<double> y(size);
    customPlot->addGraph();
    customPlot->graph(0)->setPen(QPen(Qt::blue, 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    for (int i = 0; i < size; ++i)
    {
        x[i] = i;
        y[i] = 20000 * sin(0.2 * i);
    }
    QPen pen(Qt::black, 2);
    customPlot->xAxis->setBasePen(pen);
    customPlot->yAxis->setBasePen(pen);
    QFont axisFont("Arial", 20);
    axisFont.setBold(true);
    customPlot->xAxis->setLabelFont(axisFont);
    customPlot->xAxis->setTickLabelFont(axisFont);
    customPlot->yAxis->setLabelFont(axisFont);
    customPlot->yAxis->setTickLabelFont(axisFont);
    customPlot->graph(0)->setData(x, y);
    customPlot->graph(0)->setPen(QPen(Qt::blue, 3));
    customPlot->xAxis->setLabel("Time (time steps)");
    customPlot->yAxis->setLabel("ADC Channels");
    customPlot->xAxis->setRange(0, 2048);
    customPlot->yAxis->setRange(-30000, 30000);
    customPlot->xAxis->rescale();
    customPlot->yAxis->rescale();
    customPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables);
    customPlot->axisRect()->setRangeDrag(Qt::Horizontal | Qt::Vertical);
    customPlot->axisRect()->setRangeZoom(Qt::Horizontal | Qt::Vertical);
    customPlot->axisRect()->setRangeZoomAxes(customPlot->xAxis, customPlot->yAxis);
    customPlot->setSelectionRectMode(QCP::srmZoom);

    customPlot->replot(QCustomPlot::rpQueuedRefresh);
    customPlot->addGraph();
    customPlot->graph(1)->setPen(QPen(Qt::red, 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    customPlot->graph(1)->setName("Prony Fit");
}

void MainWindow::UpdateGraph()
{
    size = DFR.event_waveform.wf.size();
    if (size > 1)
    {
        ConfigManager *c = channel(currChannel);

        QVector<double> x(size);
        for (int i = 0; i < size; ++i)
            x[i] = i;

        if (action_Show_Fourier_Transform->isChecked())
        {
            int32_t gateVal = 20;
            if (xLeftBoundary > 0 && xLeftBoundary < (int)DFR.event_waveform.wf.size())
                gateVal = xLeftBoundary;
            const int32_t gate = gateVal;

            DFR.event_waveform.Set_Zero_Level_Area(gate);
            FourierFilter FF(DFR.event_waveform.wf, DFR.event_waveform.Get_Zero_Level(), gate);
            FF.forwardTransform();

            vector<double> y0 = FF.getFourierTransformedSignal();
            QVector<double> y(y0.begin(), y0.end());

            customPlot->graph(0)->setData(x, y);
            customPlot->graph(1)->data()->clear();

            if (customPlot->yAxis->scaleType() != QCPAxis::stLogarithmic)
            {
                customPlot->yAxis->setRange(1e-12, 1e6); // avoid log transition from negative range
                customPlot->yAxis->setScaleType(QCPAxis::stLogarithmic);
            }

            customPlot->xAxis->rescale();
            customPlot->yAxis->rescale();
            customPlot->replot();
        }
        else
        {
            QVector<double> y(DFR.event_waveform.wf.begin(), DFR.event_waveform.wf.end());
            customPlot->graph(0)->setData(x, y);
            customPlot->yAxis->setScaleType(QCPAxis::stLinear);

            if (action_Show_Filtered->isChecked())
            {
                int32_t gate = 0;
                if (xLeftBoundary > 0 && xLeftBoundary < DFR.event_waveform.wf.size())
                    gate = xLeftBoundary;
                else
                    gate = 20;
                DFR.event_waveform.Set_Zero_Level_Area(gate);
                FourierFilter FF(DFR.event_waveform.wf, DFR.event_waveform.Get_Zero_Level(), gate);
                FF.forwardTransform();
                if (passfilter > 0 && passfilter < DFR.event_waveform.wf.size())
                {
                    FF.applyLowPassFilter(passfilter);
                    FF.backwardTransform();
                    vector<int32_t> y0 = FF.getFilteredSignal();
                    QVector<double> yfilter(y0.begin(), y0.end());
                    customPlot->graph(1)->setData(x, yfilter);
                }
                else
                    customPlot->graph(1)->data()->clear();
            }
            else
            {
                customPlot->graph(1)->data()->clear();

                if (action_Show_Prony_Fit && action_Show_Prony_Fit->isChecked() &&
                    !action_Show_Filtered->isChecked() &&
                    !action_Show_Fourier_Transform->isChecked())
                {
                    ChannelEntry poleWaveform = DFR.event_waveform;

                    if (c)
                    {
                        poleWaveform.Set_Zero_Level_Area(c->leftBoundary);
                        poleWaveform.SetBoarders(c->leftBoundary, c->rightBoundary);
                    }
                    else
                    {
                        poleWaveform.Set_Zero_Level_Area(60);
                        poleWaveform.SetBoarders(50, 100);
                    }

                    float zl = poleWaveform.CalculateZlwithNoisePeaks(160);
                    poleWaveform.Get_time();

                    if (c && c->UseSmartScope == 1)
                        poleWaveform.AssumeSmartScope();

                    std::vector<float> positive_wf(poleWaveform.wf.size());
                    for (size_t i = 0; i < poleWaveform.wf.size(); i++)
                    {
                        positive_wf[i] = zl - (float)poleWaveform.wf[i];
                    }

                    int gate_beg = poleWaveform.GetLeftBoarder();
                    int gate_end = poleWaveform.GetRightBoarder();

                    SaturatedDischargeFitter disFitter(gate_beg, gate_end);
                    disFitter.SetTauBounds(14.0f, 20.0f, 60.0f, 85.0f);
                    disFitter.SetWaveform(positive_wf, 0.0f);
                    disFitter.SetSignalBegin(gate_beg - 1);

                    float integral = 0.0f;

                    if (disFitter.DetectSaturation(2.0f))
                    {
                        disFitter.Fit(15);
                        integral = disFitter.GetHybridIntegral(gate_beg, gate_end);
                    }
                    else
                    {
                        if (poleWaveform.Get_Amplitude() < 3000)
                            disFitter.SetFixedTauValues(6.4f, 19.5f);

                        disFitter.SetStep(2);
                        disFitter.Fit(15);
                        integral = disFitter.GetIntegral(gate_beg, gate_end);
                    }

                    lastCalculatedRSquare = disFitter.GetRSquare();

                    QVector<double> y_fit(size);
                    for (int i = 0; i < size; ++i)
                    {
                        float fit_value = disFitter.GetFitValue(i);
                        y_fit[i] = zl - fit_value;
                    }

                    customPlot->graph(1)->setData(x, y_fit);
                    customPlot->graph(1)->setPen(QPen(disFitter.IsSaturated() ? Qt::darkMagenta : Qt::magenta, 2, Qt::SolidLine));

                    cout << (disFitter.IsSaturated() ? "[SATURATED] " : "")
                         << "Discharge Fit: A=" << disFitter.GetAmplitude()
                         << ", Integral=" << integral
                         << ", τ_c=" << disFitter.GetTauC()
                         << ", τ_e=" << disFitter.GetTauE()
                         << ", χ²=" << disFitter.GetChiSquare()
                         << ", 1-R²=" << 1. - disFitter.GetRSquare() << endl;
                }
                else
                {
                    customPlot->graph(1)->data()->clear();
                }
            }

            customPlot->yAxis->rescale();
            customPlot->xAxis->rescale();
            customPlot->replot();

            ChannelEntry tempWfData = DFR.event_waveform;
            if (m_histogramWindow && m_histogramWindow->isVisible() && tempWfData.wf.size() > 0)
            {
                PeaksInfo *sci = new PeaksInfo();
                if (c)
                    tempWfData.Set_Zero_Level_Area(c->leftBoundary);
                else
                    tempWfData.Set_Zero_Level_Area(60);
                sci->zl = tempWfData.CalculateZlwithNoisePeaks(130);
                sci->zl_rms = tempWfData.Get_Zero_Level_RMS();

                if (c)
                    tempWfData.SetBoarders(c->leftBoundary, c->rightBoundary);
                else
                    tempWfData.SetBoarders(50, 100);

                sci->ADC_ID = tempWfData.ADCID;
                int count = 0;

                clearSmartScopeLines();

                while (true)
                {
                    SinglePeakInfo peakInfo;

                    tempWfData.SetBoarders(c ? c->leftBoundary : 50,
                                           c ? c->rightBoundary : 100);

                    int pp = tempWfData.Get_time();
                    peakInfo.amp = tempWfData.Get_Amplitude();
                    if (c && c->UseSmartScope == 1)
                    {
                        tempWfData.AssumeSmartScope();
                        smartScopeLeft = tempWfData.GetLeftBoarder();
                        smartScopeRight = tempWfData.GetRightBoarder();
                        updateSmartScopeLines(smartScopeLeft, smartScopeRight);
                    }

                    peakInfo.time = tempWfData.Get_time_gauss();

                    peakInfo.charge = tempWfData.Get_Charge();
                    peakInfo.II = tempWfData.GetIntegralInfo();
                    if (peakInfo.amp < 500 && count > 0)
                        break;

                    sci->AddPeak(peakInfo);
                    if (WriteMode == "Single")
                        break;
                    count++;
                    tempWfData.DeleteCurrentPeak();
                }
                m_histogramWindow->setEventValues(sci->amp(), sci->charge(), sci->time(), lastCalculatedRSquare);
                delete sci;
            }
        }
    }
}

void MainWindow::updateSmartScopeLines(int left, int right)
{
    if (!action_UseSmartScope->isChecked())
    {
        clearSmartScopeLines();
        return;
    }

    if (left >= 0 && right > left)
    {
        if (lineSmartScopeLeft->parentPlot())
            customPlot->removeItem(lineSmartScopeLeft);
        if (lineSmartScopeRight->parentPlot())
            customPlot->removeItem(lineSmartScopeRight);

        lineSmartScopeLeft = new QCPItemLine(customPlot);
        lineSmartScopeRight = new QCPItemLine(customPlot);

        lineSmartScopeLeft->setLayer("CustomLayer");
        lineSmartScopeLeft->setPen(QPen(Qt::gray, 2, Qt::DashLine));
        lineSmartScopeLeft->setClipAxisRect(customPlot->axisRect());
        lineSmartScopeLeft->setClipToAxisRect(true);

        lineSmartScopeRight->setLayer("CustomLayer");
        lineSmartScopeRight->setPen(QPen(Qt::gray, 2, Qt::DashLine));
        lineSmartScopeRight->setClipAxisRect(customPlot->axisRect());
        lineSmartScopeRight->setClipToAxisRect(true);

        double yMin = -70000;
        double yMax = 70000;

        lineSmartScopeLeft->start->setType(QCPItemPosition::ptPlotCoords);
        lineSmartScopeLeft->end->setType(QCPItemPosition::ptPlotCoords);
        lineSmartScopeLeft->start->setCoords(left, yMin);
        lineSmartScopeLeft->end->setCoords(left, yMax);

        lineSmartScopeRight->start->setType(QCPItemPosition::ptPlotCoords);
        lineSmartScopeRight->end->setType(QCPItemPosition::ptPlotCoords);
        lineSmartScopeRight->start->setCoords(right, yMin);
        lineSmartScopeRight->end->setCoords(right, yMax);

        lineSmartScopeLeft->setVisible(true);
        lineSmartScopeRight->setVisible(true);

        smartScopeLeft = left;
        smartScopeRight = right;

        customPlot->replot();

        qDebug() << "Smart scope lines updated: X positions =" << left << "to" << right;
    }
    else
    {
        clearSmartScopeLines();
    }
}

void MainWindow::clearSmartScopeLines()
{
    if (lineSmartScopeLeft && lineSmartScopeLeft->parentPlot())
    {
        lineSmartScopeLeft->setVisible(false);
    }
    if (lineSmartScopeRight && lineSmartScopeRight->parentPlot())
    {
        lineSmartScopeRight->setVisible(false);
    }
    smartScopeLeft = 0;
    smartScopeRight = 0;
}

void MainWindow::onMouseMove(QMouseEvent *event)
{
    double x = customPlot->xAxis->pixelToCoord(event->pos().x());
    double y = customPlot->yAxis->pixelToCoord(event->pos().y());
    currentX = x;
    coordinateLabel->setText(QString("X: %1, Y: %2").arg(x).arg(y));
}

void MainWindow::onPlotDoubleClick(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        customPlot->xAxis->setRange(0, DFR.event_waveform.wf.size());
        customPlot->yAxis->rescale();
        customPlot->replot();
        ReDrawBoundaries();
    }
}

void MainWindow::ReDrawBoundaries()
{
    double yMin = -70000;
    double yMax = 70000;

    lineLeft->start->setType(QCPItemPosition::ptPlotCoords);
    lineLeft->end->setType(QCPItemPosition::ptPlotCoords);
    lineLeft->start->setCoords(xLeftBoundary, yMin);
    lineLeft->end->setCoords(xLeftBoundary, yMax);

    lineRight->start->setType(QCPItemPosition::ptPlotCoords);
    lineRight->end->setType(QCPItemPosition::ptPlotCoords);
    lineRight->start->setCoords(xRightBoundary, yMin);
    lineRight->end->setCoords(xRightBoundary, yMax);

    if (action_UseSmartScope->isChecked() &&
        lineSmartScopeLeft->visible() &&
        smartScopeLeft >= 0 &&
        smartScopeRight > smartScopeLeft)
    {
        lineSmartScopeLeft->start->setType(QCPItemPosition::ptPlotCoords);
        lineSmartScopeLeft->end->setType(QCPItemPosition::ptPlotCoords);
        lineSmartScopeLeft->start->setCoords(smartScopeLeft, yMin);
        lineSmartScopeLeft->end->setCoords(smartScopeLeft, yMax);

        lineSmartScopeRight->start->setType(QCPItemPosition::ptPlotCoords);
        lineSmartScopeRight->end->setType(QCPItemPosition::ptPlotCoords);
        lineSmartScopeRight->start->setCoords(smartScopeRight, yMin);
        lineSmartScopeRight->end->setCoords(smartScopeRight, yMax);
    }
    else if (!action_UseSmartScope->isChecked())
    {
        clearSmartScopeLines();
    }

    customPlot->replot(QCustomPlot::rpQueuedRefresh);
}

void MainWindow::on_channelSpinBox_valueChanged(int)
{
    currChannel = (int16_t)channelSpinBox->value();

    ConfigManager *c = channel(currChannel);
    if (c)
        BranchName->setText(QString::fromStdString(c->name));
    else
        BranchName->setText(QString("<channel %1 not in map>").arg(currChannel));

    if (c && xLeftBoundary != c->leftBoundary)
    {
        xLeftBoundary = c->leftBoundary;
        LeftBoundaryEdit->setText(QString("%1").arg(xLeftBoundary));
    }

    if (c && xRightBoundary != c->rightBoundary)
    {
        xRightBoundary = c->rightBoundary;
        RightBoundaryEdit->setText(QString("%1").arg(xRightBoundary));
    }

    applyChannelSettingsToUI(currChannel);
    clearSmartScopeLines();

    if (m_histogramWindow && !m_histogramWindow.isNull() && m_histogramWindow->isVisible())
    {
        m_histogramWindow->onChannelChanged(currChannel);
    }
}

void MainWindow::on_eventSpinBox_valueChanged(int)
{
    if (m_programmaticallyChangingEvent)
        return;

    if (!channel(currChannel))
        return;

    DFR.event_waveform.Initialize();
    currEvent = (int32_t)eventSpinBox->value();
    int64_t indexedEvents = DFR.getIndexedEventsCount();

    if (indexedEvents > 0 && currEvent >= indexedEvents)
    {
        currEvent = indexedEvents - 1;
        eventSpinBox->setValue(currEvent);
        return;
    }

    if (DFR.FileIsSet == 1 && indexedEvents > 0 && currEvent < indexedEvents && currEvent >= 0)
    {
        DFR.ReadEvent(currEvent, currChannel);

        if (!m_eventFilterWidget || !m_eventFilterWidget->isFilteringEnabled() || currentEventPassesFilters())
        {
            UpdateGraph();
        }
    }
}

void MainWindow::on_FrequencySpinBox_valueChanged(int)
{
    passfilter = (int32_t)FrequencySpinBox->value();
    if (DFR.FileIsSet == 1 && currEvent < DFR.GetTotalEvents() && currEvent >= 0 && action_Show_Filtered->isChecked() && !action_Show_Fourier_Transform->isChecked())
    {
        UpdateGraph();
    }
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_A)
    {
        xLeftBoundary = (int32_t)currentX;
        ReDrawBoundaries();
        LeftBoundaryEdit->setText(QString("%1").arg(xLeftBoundary));
    }
    if (event->key() == Qt::Key_D)
    {
        xRightBoundary = (int32_t)currentX;
        ReDrawBoundaries();
        RightBoundaryEdit->setText(QString("%1").arg(xRightBoundary));
    }
    if (event->key() == Qt::Key_F)
    {
        FrequencySpinBox->setValue((int32_t)currentX);
    }
    if (event->key() == Qt::Key_F5)
    {
        ReDrawBoundaries();
    }
}

void MainWindow::on_NextEventButton_clicked()
{
    if (m_programmaticallyChangingEvent)
        return;

    if (!channel(currChannel))
        return;

    m_programmaticallyChangingEvent = true;

    if (currEvent < 0)
        currEvent = 0;

    int64_t indexedEvents = DFR.getIndexedEventsCount();

    if (DFR.FileIsSet == 1 && currEvent < indexedEvents - 1)
    {
        bool NonEmpty = false;
        int originalEvent = currEvent;

        currEvent++;

        while (currEvent < indexedEvents)
        {
            DFR.ReadEvent(currEvent, currChannel);

            if (DFR.event_waveform.wf.size() > 0)
            {
                if (!m_eventFilterWidget || !m_eventFilterWidget->isFilteringEnabled() ||
                    currentEventPassesFilters())
                {
                    NonEmpty = true;
                    eventSpinBox->setValue(currEvent);
                    UpdateGraph();
                    break;
                }
            }

            currEvent++;
        }

        if (!NonEmpty)
        {
            std::cout << "No more events matching filters" << std::endl;
            currEvent = originalEvent;
            eventSpinBox->setValue(currEvent);
        }
    }

    m_programmaticallyChangingEvent = false;
}

void MainWindow::on_PreviousEventButton_clicked()
{
    if (m_programmaticallyChangingEvent)
        return;

    if (!channel(currChannel))
        return;

    m_programmaticallyChangingEvent = true;

    int64_t indexedEvents = DFR.getIndexedEventsCount();

    if (currEvent > indexedEvents)
        currEvent = indexedEvents;

    if (DFR.FileIsSet == 1 && currEvent >= 1)
    {
        bool NonEmpty = false;
        int originalEvent = currEvent;

        currEvent--;

        while (currEvent >= 0)
        {
            DFR.ReadEvent(currEvent, currChannel);

            if (DFR.event_waveform.wf.size() > 0)
            {
                if (!m_eventFilterWidget || !m_eventFilterWidget->isFilteringEnabled() ||
                    currentEventPassesFilters())
                {
                    NonEmpty = true;
                    eventSpinBox->setValue(currEvent);
                    UpdateGraph();
                    break;
                }
            }

            currEvent--;
        }

        if (!NonEmpty)
        {
            std::cout << "No previous events matching filters" << std::endl;
            currEvent = originalEvent;
            eventSpinBox->setValue(currEvent);
        }
    }

    m_programmaticallyChangingEvent = false;
}

void MainWindow::on_SetChannelBoundaries_clicked()
{
    ConfigManager *c = channel(currChannel);
    if (!c)
        return;

    c->leftBoundary = xLeftBoundary;
    c->rightBoundary = xRightBoundary;
    c->UseSpline = action_UseSpline->isChecked();
    c->UseSmartScope = action_UseSmartScope->isChecked();
    c->SignalNegative = action_Signal_is_Negative->isChecked();
    c->UseFourierFiltering = action_Use_Fourier_Filtering->isChecked();
    c->FrequencyCutoff = passfilter;
    c->UseFitPeaks = action_Fit_Peaks->isChecked();
    c->RestoreClippedEvents = action_Restore_Clipped_Events->isChecked();
}

void MainWindow::on_SetAllChannelsBoundaries_clicked()
{
    for (auto &kv : channels)
    {
        ConfigManager *c = kv.second;
        if (!c)
            continue;
        c->leftBoundary = xLeftBoundary;
        c->rightBoundary = xRightBoundary;
        c->UseSpline = action_UseSpline->isChecked();
        c->UseSmartScope = action_UseSmartScope->isChecked();
        c->SignalNegative = action_Signal_is_Negative->isChecked();
        c->UseFitPeaks = action_Fit_Peaks->isChecked();
        c->RestoreClippedEvents = action_Restore_Clipped_Events->isChecked();
    }
}

void MainWindow::on_setBranchName_clicked()
{
    if (ConfigManager *c = channel(currChannel))
        c->name = BranchName->displayText().toStdString();
}

void MainWindow::on_SaveConfigButton_clicked()
{
    if (fileName != "")
        ConfigManager::saveToJson(fileName.left(fileName.lastIndexOf(".")).toUtf8().toStdString() + ".json", channels);
}

void MainWindow::on_action_Open_triggered()
{
    fileName = QFileDialog::getOpenFileName(
        this, tr("Open File"), "~",
        tr("binary files ( *.data *.bin)"));

    if (fileName != "")
    {
        if (!showEventLimitDialog())
        {
            return;
        }

        auto a = (fileName.toUtf8().constData());
        QApplication::processEvents();

        FileNameLabel->setText("Open File: " + fileName);
        std::cout << a << " is set" << std::endl;

        DFR.~Worker();
        new (&DFR) Worker();
        DFR.setName(a);

        DFR.setMaxEventLimit(maxReadoutEvents);

        ProgressDialog *progressDialog = new ProgressDialog(this);

        if (maxReadoutEvents == -1)
        {
            progressDialog->setWindowTitle("Indexing file (reading all events)...");
        }
        else
        {
            progressDialog->setWindowTitle(QString("Indexing file (max %1 events)...").arg(maxReadoutEvents));
        }

        QThread *thread = new QThread();

        DFR.moveToThread(thread);
        connect(timer, &QTimer::timeout, this, &MainWindow::onTimeout);
        timer->start(100);
        connect(thread, &QThread::started, [=]()
                { DFR.doWork(progressDialog, a); });
        connect(this, &MainWindow::progressUpdated, progressDialog, &ProgressDialog::updateProgress);

        connect(progressDialog, &QDialog::finished, thread, &QThread::quit);
        connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        connect(thread, &QThread::finished, timer, &QTimer::stop);

        connect(thread, &QThread::finished, this, [this]()
                { updateEventCountDisplay(); });

        progressDialog->show();
        thread->start();
        progressDialog->exec();
    }
    else
    {
        std::cout << "File NOT chosen" << std::endl;
    }
}

void MainWindow::on_action_Scan_ADC_Devices_triggered()
{
    if (!DFR.FileIsSet)
    {
        QMessageBox::warning(this, "Scan ADC Devices",
                             "Open a binary file first.");
        return;
    }

    DFR.setName(fileName.toUtf8().constData());

    scanMode = true;

    ProgressDialog *progressDialog = new ProgressDialog(this);
    progressDialog->setWindowTitle("Scanning file for ADC devices...");

    QThread *thread = new QThread();

    DFR.moveToThread(thread);
    connect(timer, &QTimer::timeout, this, &MainWindow::onTimeout);
    timer->start(100);
    connect(thread, &QThread::started, [=]()
            { DFR.doScan(progressDialog); });
    connect(this, &MainWindow::progressUpdated, progressDialog, &ProgressDialog::updateProgress);

    connect(progressDialog, &QDialog::finished, thread, &QThread::quit);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, timer, &QTimer::stop);

    progressDialog->show();
    thread->start();
    progressDialog->exec();

    scanMode = false;

    std::vector<uint32_t> scanned = DFR.lastScanResult;

    if (scanned.empty())
    {
        QMessageBox::warning(this, "Scan ADC Devices",
                             "No ADC devices found in the file.");
        return;
    }

    QStringList lines;
    lines << "ADC devices found in file:";
    for (size_t i = 0; i < scanned.size(); ++i)
        lines << QString("  [%1]  0x%2").arg(i).arg(scanned[i], 8, 16, QChar('0'));

    bool sameIds = (scanned.size() == DataFormat::adcmap.size());
    if (sameIds)
    {
        for (uint32_t sn : scanned)
            if (DataFormat::adcmap.find(sn) == DataFormat::adcmap.end())
            {
                sameIds = false;
                break;
            }
    }

    if (sameIds)
    {
        lines << "\nCurrent ADC map already contains all of these IDs.";
        QMessageBox::information(this, "Scan ADC Devices", lines.join('\n'));
        return;
    }

    QStringList missing, extra;
    for (uint32_t sn : scanned)
        if (DataFormat::adcmap.find(sn) == DataFormat::adcmap.end())
            missing << QString("0x%1").arg(sn, 8, 16, QChar('0'));
    for (auto &kv : DataFormat::adcmap)
    {
        bool found = false;
        for (uint32_t sn : scanned)
            if (sn == kv.first)
            {
                found = true;
                break;
            }
        if (!found)
            extra << QString("0x%1").arg(kv.first, 8, 16, QChar('0'));
    }

    if (!missing.isEmpty())
        lines << "\nMissing from current map: " + missing.join(", ");
    if (!extra.isEmpty())
        lines << "In map but not in file: " + extra.join(", ");

    lines << "\nReplace the current ADC map with the scanned one?";
    auto ans = QMessageBox::question(this, "Scan ADC Devices",
                                     lines.join('\n'),
                                     QMessageBox::Yes | QMessageBox::No,
                                     QMessageBox::No);
    if (ans != QMessageBox::Yes)
        return;

    DFR.setAdcMapFromIds(scanned);

    std::string path;
    if (!m_startupConfigDir.isEmpty())
        path = (m_startupConfigDir + "/adcmap.json").toStdString();
    else
    {
        std::string exeDir = QCoreApplication::applicationDirPath().toStdString();
        std::string cfgDir = AdcMapConfig::findConfigsDir(exeDir);
        if (cfgDir.empty())
        {
            QString newDir = QDir(QString::fromStdString(exeDir)).absoluteFilePath("../configs");
            QDir().mkpath(newDir);
            cfgDir = newDir.toStdString();
        }
        path = cfgDir + "/adcmap.json";
    }

    if (AdcMapConfig::save(path, DataFormat::adcmap))
        QMessageBox::information(this, "Scan ADC Devices",
                                 QString("ADC map updated: %1 device(s).\nSaved to:\n%2")
                                     .arg(scanned.size())
                                     .arg(QString::fromStdString(path)));
    else
        QMessageBox::warning(this, "Scan ADC Devices",
                             "ADC map updated in memory, but failed to save adcmap.json.");
}

void MainWindow::on_action_Open_Config_triggered()
{
    QString configName = QFileDialog::getOpenFileName(
        this, tr("Open File"), "~",
        tr("config files ( *.json)"));

    if (configName.isEmpty())
    {
        std::cout << "File NOT chosen" << std::endl;
        return;
    }

    std::cout << configName.toStdString() << endl;

    for (auto &kv : channels)
        delete kv.second;
    channels.clear();

    try
    {
        channels = ConfigManager::loadFromJson(configName.toStdString());
    }
    catch (const std::exception &e)
    {
        QMessageBox::warning(this, "Open Config",
                             QString("Failed to load config:\n%1").arg(e.what()));
        return;
    }

    if (channels.empty())
    {
        QMessageBox::warning(this, "Open Config", "Config contains no channels.");
        return;
    }

    if (channels.find(currChannel) == channels.end())
        currChannel = channels.begin()->first;

    {
        QSignalBlocker blocker(channelSpinBox);
        channelSpinBox->setRange(channels.begin()->first, channels.rbegin()->first);
        channelSpinBox->setValue(currChannel);
    }

    if (ConfigManager *c = channel(currChannel))
        BranchName->setText(QString::fromStdString(c->name));

    applyChannelSettingsToUI(currChannel);

    if (m_histogramWindow && !m_histogramWindow.isNull() && m_histogramWindow->isVisible())
    {
        m_histogramWindow->onChannelChanged(currChannel);
    }
}

void MainWindow::on_action_Show_Fourier_Transform_changed()
{
    if (DFR.FileIsSet == 1 && currEvent < DFR.GetTotalEvents() && currEvent >= 0)
        UpdateGraph();
}

void MainWindow::on_action_Show_Filtered_changed()
{
    if (DFR.FileIsSet == 1 && currEvent < DFR.GetTotalEvents() && currEvent >= 0)
        UpdateGraph();
}

void MainWindow::windowEnable()
{
    setEnabled(true);
}

void MainWindow::windowDisable()
{
    setEnabled(false);
}

void MainWindow::showContextMenu(const QPoint &pos)
{
    windowDisable();
    QMenu contextMenu(tr("Save Menu"), this);
    connect(&contextMenu, &QMenu::aboutToHide, this, &MainWindow::windowEnable);

    QAction actionSavePng("Save Plot as PNG", this);
    connect(&actionSavePng, &QAction::triggered, this, &MainWindow::savePlotAsPng);

    QAction actionSaveJpeg("Save Plot as JPEG", this);
    connect(&actionSaveJpeg, &QAction::triggered, this, &MainWindow::savePlotAsJpeg);

    QAction actionSavePdf("Save Plot as PDF", this);
    connect(&actionSavePdf, &QAction::triggered, this, &MainWindow::savePlotAsPdf);

    customPlot->clearItems();

    contextMenu.addAction(&actionSavePng);
    contextMenu.addAction(&actionSaveJpeg);
    contextMenu.addAction(&actionSavePdf);

    contextMenu.exec(pos);
}

void MainWindow::savePlotAsPng()
{
    QString fileName = QFileDialog::getSaveFileName(this, tr("Save Plot as PNG"), "", tr("PNG Files (*.png)"));
    if (!fileName.isEmpty())
    {
        customPlot->savePng(fileName);
    }
}

void MainWindow::savePlotAsJpeg()
{
    QString fileName = QFileDialog::getSaveFileName(this, tr("Save Plot as JPEG"), "", tr("JPEG Files (*.jpeg *.jpg)"));
    if (!fileName.isEmpty())
    {
        customPlot->saveJpg(fileName);
    }
}

void MainWindow::savePlotAsPdf()
{
    QString fileName = QFileDialog::getSaveFileName(this, tr("Save Plot as PDF"), "", tr("PDF Files (*.pdf)"));
    if (!fileName.isEmpty())
    {
        customPlot->savePdf(fileName);
    }
}

MainWindow::~MainWindow()
{
    for (auto &kv : channels)
        delete kv.second;
    channels.clear();
    delete ui;
}

void MainWindow::onTimeout()
{
    if (scanMode)
        emit progressUpdated(static_cast<int>(100 * DFR.getScanProgress()));
    else
        emit progressUpdated(1000 * DFR.getIndexationProgress());
    timer->start(100);
}

void MainWindow::on_SetFileAnalysisButton_clicked()
{
    QFileDialog *fileDialog = new QFileDialog(this);
    fileDialog->setWindowTitle("Select one or more files to open");
    fileDialog->setDirectory(QFileInfo(fileName).absolutePath());
    fileDialog->setNameFilter("Binary files (*.data)");
    fileDialog->setFileMode(QFileDialog::ExistingFiles);

    connect(fileDialog, &QFileDialog::accepted, this, [this, fileDialog]()
            {
                QStringList files = fileDialog->selectedFiles();
                processFiles(files);
                fileDialog->deleteLater(); });

    fileDialog->show();
    return;
}

void MainWindow::processFiles(const QStringList &files)
{
    std::vector<Progress *> progress_vector;
    for (const auto &file : files)
    {
        progress_vector.push_back(new Progress(file.toStdString()));
    }

    QPointer<ProgressWidget> progressWidget = new ProgressWidget(progress_vector, this);
    progressWidget->setAttribute(Qt::WA_DeleteOnClose);
    progressWidget->setWindowModality(Qt::ApplicationModal);

    progressWidget->setWindowFlags(Qt::Dialog | Qt::WindowTitleHint |
                                   Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);
    progressWidget->show();

    p.~thread_pool();
    new (&p) ctpl::thread_pool((int32_t)ThreadsSpinBox->value() + 1);

    QTimer *updateTimer = new QTimer(this);
    connect(updateTimer, &QTimer::timeout, progressWidget, &ProgressWidget::updateProgress);
    updateTimer->start(200);

    connect(progressWidget, &ProgressWidget::requestUpdate, this, [=]()
            { progressWidget->setProgressList(progress_vector); });
    std::atomic<bool> *StopAnalysis = new std::atomic<bool>(false);

    p.push([=](int id)
           {
        while (StopAnalysis->load()==false) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            
            if (progressWidget) QMetaObject::invokeMethod(progressWidget, [progressWidget]() {
                progressWidget->updateProgress();
            }, Qt::QueuedConnection);
        } });

    for (auto &analysis_process : progress_vector)
    {
        p.push([=](int id)
               {
                    if (StopAnalysis->load() || !progressWidget)
                        return;

                    QMetaObject::invokeMethod(progressWidget, &ProgressWidget::requestUpdate, Qt::QueuedConnection);

                    connect(progressWidget, &ProgressWidget::requestUpdate, this, [=]()
                            { progressWidget->setProgressList(progress_vector); });

                    analysis_process->active = true;
                    DataFileReader DFR1;
                    DFR1.setName(analysis_process->fileName.c_str(), channels);
                    DFR1.SetWriteMode(WriteMode);
                    DFR1.CreateRootFile();
                    auto connection = connect(progressWidget, &ProgressWidget::aboutToClose, [&DFR1, &StopAnalysis]()
                            {DFR1.SetStopAnalysis(true);StopAnalysis->store(true); });
                    DFR1.ConsequentialEventsReading(analysis_process);
                    DFR1.SaveRootFile();
                    analysis_process->active = false;
                    analysis_process->processed = true;
                    disconnect(connection);
                    QMetaObject::invokeMethod(progressWidget, &ProgressWidget::requestUpdate, Qt::QueuedConnection); });
    }

    QTimer *completionTimer = new QTimer(this);
    connect(completionTimer, &QTimer::timeout, this, [=]()
            {
        bool all_done = true;
        for (auto progress : progress_vector) {
            if (!progress->processed) {
                all_done = false;
                break;
            }
        }
        
        if (all_done || StopAnalysis->load()==true) {
            updateTimer->stop();
            completionTimer->stop();
            updateTimer->deleteLater();
            completionTimer->deleteLater();
            delete StopAnalysis; 
            return;
        } });
    completionTimer->start(500);
}

void MainWindow::on_MultiplePeaksCheckBox_stateChanged(int state)
{
    WriteMode = (state == Qt::Checked) ? "Multiple" : "Single";
}

void MainWindow::on_action_Show_Histogram_triggered()
{
    if (m_histogramWindow.isNull())
    {
        m_histogramWindow = new HistogramWindow(this);
        m_histogramWindow->setAnalysisThreadPool(&p);
    }

    m_histogramWindow->setDefaultEventLimit(maxReadoutEvents);
    m_histogramWindow->onChannelChanged(currChannel);

    m_histogramWindow->show();
    m_histogramWindow->raise();
    m_histogramWindow->activateWindow();
}

void MainWindow::on_action_Event_Filter_triggered()
{
    qDebug() << "Event Filter action triggered!";

    if (m_eventFilterWidget.isNull())
    {
        qDebug() << "Creating new EventFilterWidget";
        m_eventFilterWidget = new EventFilterWidget(this);

        m_eventFilterWidget->setWindowFlags(Qt::Window | Qt::WindowTitleHint |
                                            Qt::WindowCloseButtonHint | Qt::WindowMinMaxButtonsHint);

        m_eventFilterWidget->setWindowModality(Qt::ApplicationModal);

        connect(m_eventFilterWidget, &EventFilterWidget::filtersChanged,
                this, &MainWindow::onEventFilterChanged);
    }

    qDebug() << "Showing EventFilterWidget at position:" << pos();

    m_eventFilterWidget->show();
    m_eventFilterWidget->raise();
    m_eventFilterWidget->activateWindow();

    m_eventFilterWidget->setWindowState((m_eventFilterWidget->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    m_eventFilterWidget->setFocus();
}

void MainWindow::on_action_Save_Config_As_triggered()
{
    std::string exeDir = QCoreApplication::applicationDirPath().toStdString();
    std::string cfgRoot = AdcMapConfig::findConfigsDir(exeDir);
    if (cfgRoot.empty())
    {
        QString newDir = QDir(QString::fromStdString(exeDir)).absoluteFilePath("../configs");
        QDir().mkpath(newDir);
        cfgRoot = newDir.toStdString();
    }

    ConfigSelectorDialog dlg(QString::fromStdString(cfgRoot), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    QString name = dlg.selected();
    if (name.isEmpty())
    {
        QMessageBox::warning(this, "Save Config As", "No name provided.");
        return;
    }

    QString cfgDir = QString::fromStdString(
        AdcMapConfig::ensureConfigDir(cfgRoot, name.toStdString()));

    if (ConfigManager *c = channel(currChannel))
    {
        c->leftBoundary = xLeftBoundary;
        c->rightBoundary = xRightBoundary;
        c->UseSpline = action_UseSpline->isChecked();
        c->UseSmartScope = action_UseSmartScope->isChecked();
        c->SignalNegative = action_Signal_is_Negative->isChecked();
        c->UseFourierFiltering = action_Use_Fourier_Filtering->isChecked();
        c->UseFitPeaks = action_Fit_Peaks->isChecked();
        c->RestoreClippedEvents = action_Restore_Clipped_Events->isChecked();
        c->FrequencyCutoff = passfilter;
    }

    ConfigManager::saveToJson((cfgDir + "/config.json").toStdString(), channels);
    AdcMapConfig::save((cfgDir + "/adcmap.json").toStdString(), DataFormat::adcmap);

    QMessageBox::information(this, "Save Config As",
                             QString("Saved to:\n%1").arg(cfgDir));
}

void MainWindow::onEventFilterChanged()
{
}

bool MainWindow::currentEventPassesFilters()
{
    if (!m_eventFilterWidget || m_eventFilterWidget.isNull() ||
        !m_eventFilterWidget->isFilteringEnabled() ||
        !DFR.FileIsSet || DFR.event_waveform.wf.size() == 0)
        return true;

    ConfigManager *c = channel(currChannel);

    ChannelEntry filterWaveform = DFR.event_waveform;
    filterWaveform.wf = DFR.event_waveform.wf;
    PeaksInfo peaksInfo;

    if (c && !c->SignalNegative)
        filterWaveform.InvertSignal();
    if (c)
        filterWaveform.Set_Zero_Level_Area(c->leftBoundary);
    else
        filterWaveform.Set_Zero_Level_Area(60);

    peaksInfo.zl = filterWaveform.CalculateZlwithNoisePeaks(130);
    peaksInfo.zl_rms = filterWaveform.Get_Zero_Level_RMS();

    if (c)
        filterWaveform.SetBoarders(c->leftBoundary, c->rightBoundary);
    else
        filterWaveform.SetBoarders(50, 100);

    int count = 0;

    while (true)
    {
        SinglePeakInfo peakInfo;

        filterWaveform.SetBoarders(c ? c->leftBoundary : 50,
                                   c ? c->rightBoundary : 100);

        int pp = filterWaveform.Get_time();
        peakInfo.amp = filterWaveform.Get_Amplitude();

        if (c && c->UseSmartScope == 1)
            filterWaveform.AssumeSmartScope();

        peakInfo.time = filterWaveform.Get_time_gauss();
        peakInfo.charge = filterWaveform.Get_Charge();
        peakInfo.II = filterWaveform.GetIntegralInfo();

        if (peakInfo.amp < 500 && count > 0)
            break;

        peaksInfo.AddPeak(peakInfo);

        if (WriteMode == "Single")
            break;

        count++;
        filterWaveform.DeleteCurrentPeak();

        if (filterWaveform.wf.size() == 0)
        {
            break;
        }
    }

    float totalAmp = peaksInfo.amp();
    float totalCharge = peaksInfo.charge();
    float totalTime = peaksInfo.time();
    float bl = peaksInfo.zl;
    float bl_rms = peaksInfo.zl_rms;

    qDebug() << "Multiple peaks aggregate - amp:" << totalAmp
             << "charge:" << totalCharge << "time:" << totalTime;

    return m_eventFilterWidget->eventPassesFilters(totalAmp, totalCharge, totalTime, bl, bl_rms);
}

bool MainWindow::showEventLimitDialog()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Maximum Readout Events");
    dialog.setMinimumWidth(300);

    QFormLayout *formLayout = new QFormLayout(&dialog);

    QLineEdit *eventLimitEdit = new QLineEdit(&dialog);
    eventLimitEdit->setPlaceholderText("Leave empty for all events");
    eventLimitEdit->setValidator(new QIntValidator(0, 1000000000, this));

    if (maxReadoutEvents > 0)
    {
        eventLimitEdit->setText(QString::number(maxReadoutEvents));
    }

    formLayout->addRow("Maximum events to index:", eventLimitEdit);

    QLabel *infoLabel = new QLabel("Empty = all events, 0 = all events, positive number = limit", &dialog);
    infoLabel->setStyleSheet("color: gray; font-style: italic;");
    formLayout->addRow("", infoLabel);

    QDialogButtonBox *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    formLayout->addRow(buttonBox);

    QObject::connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() == QDialog::Accepted)
    {
        QString text = eventLimitEdit->text().trimmed();

        if (text.isEmpty() || text == "0")
        {
            maxReadoutEvents = -1;
        }
        else
        {
            bool ok;
            int64_t value = text.toLongLong(&ok);
            if (ok && value > 0)
            {
                maxReadoutEvents = value;
            }
            else
            {
                maxReadoutEvents = -1;
            }
        }
        return true;
    }

    return false;
}

void MainWindow::updateEventCountDisplay()
{
    if (DFR.FileIsSet)
    {
        int64_t indexedEvents = DFR.getIndexedEventsCount();

        QString message;
        if (maxReadoutEvents == -1)
        {
            message = QString("Indexed %1 events").arg(indexedEvents);
        }
        else if (indexedEvents < maxReadoutEvents)
        {
            message = QString("Indexed %1 events (file has fewer events than limit of %2)").arg(indexedEvents).arg(maxReadoutEvents);
        }
        else
        {
            message = QString("Indexed %1 events (limited to %2)").arg(indexedEvents).arg(maxReadoutEvents);
        }

        ui->statusbar->showMessage(message, 5000);

        if (indexedEvents > 0)
        {
            eventSpinBox->setMaximum(indexedEvents - 1);
        }
    }
}

void MainWindow::applyChannelSettingsToUI(int channelId)
{
    ConfigManager *c = channel(channelId);
    if (!c)
        return;

    action_UseSpline->setChecked(c->UseSpline);
    action_UseSmartScope->setChecked(c->UseSmartScope);
    action_Signal_is_Negative->setChecked(c->SignalNegative);
    action_Use_Fourier_Filtering->setChecked(c->UseFourierFiltering);
    action_Fit_Peaks->setChecked(c->UseFitPeaks);
    action_Restore_Clipped_Events->setChecked(c->RestoreClippedEvents);

    xLeftBoundary = c->leftBoundary;
    xRightBoundary = c->rightBoundary;
    LeftBoundaryEdit->setText(QString("%1").arg(xLeftBoundary));
    RightBoundaryEdit->setText(QString("%1").arg(xRightBoundary));

    passfilter = (int32_t)c->FrequencyCutoff;
    {
        QSignalBlocker blocker(FrequencySpinBox);
        FrequencySpinBox->setValue(passfilter);
    }
}

void MainWindow::saveStartupConfig()
{
    if (m_startupConfigDir.isEmpty())
        return;

    if (ConfigManager *c = channel(currChannel))
    {
        c->leftBoundary = xLeftBoundary;
        c->rightBoundary = xRightBoundary;
        c->UseSpline = action_UseSpline->isChecked();
        c->UseSmartScope = action_UseSmartScope->isChecked();
        c->SignalNegative = action_Signal_is_Negative->isChecked();
        c->UseFourierFiltering = action_Use_Fourier_Filtering->isChecked();
        c->UseFitPeaks = action_Fit_Peaks->isChecked();
        c->RestoreClippedEvents = action_Restore_Clipped_Events->isChecked();
        c->FrequencyCutoff = passfilter;
    }

    ConfigManager::saveToJson((m_startupConfigDir + "/config.json").toStdString(), channels);
    AdcMapConfig::save((m_startupConfigDir + "/adcmap.json").toStdString(), DataFormat::adcmap);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveStartupConfig();
    QMainWindow::closeEvent(event);
}