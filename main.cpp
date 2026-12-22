#include "plot.h"
#include <QtConcurrent/QtConcurrentRun>

struct Job {
    int fid = 1, mid = 1;
    Box box;
    std::vector<double> start;
    MethodParams params;
    std::vector<std::unique_ptr<StopCriterion>> criteria;
    Trace trace;
    OptimizationResult result;
    std::atomic_bool cancel{ false };
    void run() {
        params.trace = &trace;
        params.cancel = &cancel;
        result = makeOptimizer(mid)->minimize(*makeFunction(fid), box, start, criteria, params);
    }
};

class Window : public QWidget {
    QWidget* settings = new QWidget, * display = new QWidget;
    QComboBox* fun = new QComboBox, * dim = new QComboBox, * preset = new QComboBox,
                                                              * start = new QComboBox, * method = new QComboBox, * stop = new QComboBox,
                                                                                                                   * axes = new QComboBox;
    QLineEdit* lo[4], * hi[4], * x[4];
    QWidget* rows[4];
    QFormLayout* options = new QFormLayout;
    QLineEdit* prob = new QLineEdit("0.7"), * radius = new QLineEdit("0.5"),
                                                * alpha = new QLineEdit("0.9"), * seed = new QLineEdit("42"),
                                                                                   * accuracy = new QLineEdit("1e-6"), * eps = new QLineEdit("1e-7"),
                                                                                                                          * stall = new QLineEdit("100"), * limit = new QLineEdit("10000");
    QPushButton* run = new QPushButton("Запустить поиск"), * play = new QPushButton("Воспроизвести");
    QLabel* title = new QLabel, * info = new QLabel, * current = new QLabel, * hint = new QLabel;
    Plot* plot = new Plot;
    QSlider* slider = new QSlider(Qt::Horizontal);
    QTimer timer;
    QFutureWatcher<void> watcher;
    std::shared_ptr<Job> job;

    void setBox() {
        const int left[] = { -5,-2,-4,-3 }, right[] = { 5,6,2,4 }, bounds[] = { 5,10,2 };
        int id = preset->currentIndex();
        for (int i = 0; i < 4; i++) {
            rows[i]->setVisible(i < dim->currentIndex() + 2);
            x[i]->setEnabled(start->currentIndex() == 0);
            if (id < 4 && sender() == preset) {
                lo[i]->setText(QString::number(id == 3 ? left[i] : -bounds[id]));
                hi[i]->setText(QString::number(id == 3 ? right[i] : bounds[id]));
                bool ok;
                double value = x[i]->text().replace(',', '.').toDouble(&ok);
                double l = lo[i]->text().toDouble(), h = hi[i]->text().toDouble();
                if (ok && (value<l || value>h))
                    x[i]->setText(fmt(std::clamp(value, l, h)));
            }
        }
    }
    void updateOptions() {
        bool random = method->currentIndex() == 0;
        int c = stop->currentIndex();
        for (auto field : { prob,radius,alpha,seed,accuracy,eps,stall }) {
            bool visible = random;
            if (field == accuracy) visible = !random;
            if (field == eps) visible = c == 1 || (!random && c == 2);
            if (field == stall) visible = random && c == 2;
            field->setVisible(visible);
            options->labelForField(field)->setVisible(visible);
        }
    }
    void changeMethod() {
        stop->clear();
        stop->addItem("Лимит итераций");
        if (method->currentIndex() == 0)
            stop->addItems({ "Разница улучшений < ε","Без улучшений > N" });
        else
            stop->addItems({ "Длина шага < ε","Относительное изменение f < ε" });
        stop->setCurrentIndex(1);
        updateOptions();
    }
    static double number(QLineEdit* field, double l, double h, bool integer = false) {
        bool ok;
        double v = field->text().trimmed().replace(',', '.').toDouble(&ok);
        if (!ok || !std::isfinite(v) || v<l || v>h || (integer && v != std::floor(v))) {
            field->setFocus(); field->selectAll();
            throw QString("Введи %1число от %2 до %3.").arg(integer ? "целое " : "").arg(fmt(l), fmt(h));
        }
        return v;
    }
    std::shared_ptr<Job> readJob() {
        auto j = std::make_shared<Job>();
        j->fid = fun->currentIndex() + 1;
        j->mid = method->currentIndex() + 1;
        for (int i = 0; i < dim->currentIndex() + 2; i++) {
            double l = number(lo[i], -1e9, 1e9), h = number(hi[i], -1e9, 1e9);
            if (l >= h) throw QString("Для x%1 верхняя граница должна превышать нижнюю.").arg(i + 1);
            j->box.lo.push_back(l);
            j->box.hi.push_back(h);
            if (!start->currentIndex()) j->start.push_back(number(x[i], l, h));
        }
        if (start->currentIndex() == 1) {
            std::mt19937 rng(std::random_device{}());
            j->start = j->box.randomPoint(rng);
        }
        if (start->currentIndex() == 2) j->start = j->box.center();
        auto& p = j->params;
        bool random = j->mid == 1;
        if (random) {
            p.p = number(prob, 0, 1);
            p.delta0 = number(radius, 1e-9, 1e9);
            p.alpha = number(alpha, 0, 1);
            if (p.alpha >= 1) throw QString("Коэффициент α должен быть меньше 1.");
            p.seed = unsigned(number(seed, 0, 2e9, true));
        }
        else p.lineEps = number(accuracy, 1e-14, 1);
        auto& v = j->criteria;
        int c = stop->currentIndex();
        if (random && c == 2)
            v.push_back(std::make_unique<StagnationCriterion>(int(number(stall, 1, 1e8, true))));
        else if (c) {
            double e = number(eps, 1e-15, 1e6);
            if (random) v.push_back(std::make_unique<ImprovementDeltaCriterion>(e));
            else if (c == 1) v.push_back(std::make_unique<ArgDeltaCriterion>(e));
            else v.push_back(std::make_unique<RelativeFuncDeltaCriterion>(e));
        }
        v.push_back(std::make_unique<MaxIterationsCriterion>(int(number(limit, 1, random ? 1e8 : 1e7, true))));
        return j;
    }
    void launch() {
        if (!settings->isEnabled()) {
            job->cancel = true;
            run->setEnabled(false);
            return;
        }
        try { job = readJob(); }
        catch (const QString& error) { QMessageBox::warning(this, "Проверь параметры", error); return; }
        catch (const std::exception& e) { QMessageBox::warning(this, "Ошибка", e.what()); return; }
        pause();
        settings->setEnabled(false);
        display->setEnabled(false);
        run->setText("Остановить расчёт");
        watcher.setFuture(QtConcurrent::run([j = job]() {j->run(); }));
    }
    void changeSlice() {
        int pair = axes->currentData().toInt();
        int a = pair / 10, b = pair % 10;
        QStringList fixed;
        for (int d = 0; d < plot->box.dim(); ++d)
            if (d != a && d != b) fixed << "x" + QString::number(d + 1) + " = " + fmt(plot->trace.steps.back().x[d], 6);
        hint->setText(fixed.isEmpty() ? "Карта значений функции и линии уровня" :
                          "Проекция пути на срез при " + fixed.join(", "));
        plot->slice(a, b);
    }
    void finish() {
        settings->setEnabled(true);
        display->setEnabled(true);
        run->setEnabled(true);
        run->setText("Запустить поиск");
        auto& r = job->result;
        plot->trace = std::move(job->trace);
        plot->box = job->box;
        plot->fid = job->fid;
        title->setText(fun->currentText() + "   /   " + method->currentText() + "   /   " + dim->currentText() + "D");
        QString summary = "Найденная точка  " + pointText(r.x) + "\nЗначение f = " + fmt(r.f)
                          + "     ·     Итераций: " + QString::number(r.iterations) + "     ·     Вычислений f: " + QString::number(r.evaluations);
        if (job->mid == 1) summary += "\nУлучшений: " + QString::number(r.improvements) + "     ·     Радиус δ = " + fmt(r.delta);
        info->setText(summary + "\nОстановка: " + QString::fromStdString(r.stopReason));
        info->setToolTip(QString::fromStdString(makeOptimizer(job->mid)->iterationUnit()));
        QSignalBlocker block(axes);
        axes->clear();
        for (int i = 0; i < plot->box.dim(); ++i)
            for (int j = i + 1; j < plot->box.dim(); ++j)
                axes->addItem(QString("x%1 × x%2").arg(i + 1).arg(j + 1), 10 * i + j);
        changeSlice();
        slider->setMaximum(int(plot->trace.steps.size()) - 1);
        slider->setValue(slider->maximum());
        play->setEnabled(slider->maximum() > 0);
        showStep();
    }
    void showStep() {
        plot->index = slider->value();
        const auto& s = plot->trace.steps[plot->index];
        current->setText(QString("Шаг на итерации %1   ·   f = %2   ·   %3").arg(s.iteration).arg(fmt(s.f, 7), pointText(s.x, 6))
                         + (plot->trace.stride > 1 ? "   ·   путь прорежен" : ""));
        plot->update();
    }
    void pause() { timer.stop(); play->setText("Воспроизвести"); }
public:
    Window() {
        setWindowTitle("Поиск минимума функции");
        resize(1080, 825);
        auto root = new QHBoxLayout(this);
        auto left = new QVBoxLayout;
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setWidget(settings);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setMinimumWidth(354);
        left->addWidget(scroll);
        left->addWidget(run);
        root->addLayout(left);
        root->addWidget(display, 1);
        auto form = new QVBoxLayout(settings);
        auto header = [](QString text) {auto l = new QLabel(text); l->setObjectName("heading"); return l; };
        form->addWidget(header("Область поиска"));
        fun->addItems({ "Сфера","Квадратичная","Розенброк" });
        dim->addItems({ "2","3","4" });
        auto line = new QHBoxLayout;
        line->addWidget(fun, 1);
        line->addWidget(new QLabel("k"));
        line->addWidget(dim);
        form->addLayout(line);
        preset->addItems({ "[−5, 5] по всем осям","[−10, 10] по всем осям","[−2, 2] по всем осям","Прямоугольная область","Свои границы" });
        start->addItems({ "Старт вручную","Случайный старт","Центр области" });
        form->addWidget(preset);
        form->addWidget(start);
        auto table = new QHBoxLayout;
        table->addSpacing(16);
        for (auto name : { "От","До","Старт" }) table->addWidget(new QLabel(name), 1);
        form->addLayout(table);
        for (int i = 0; i < 4; ++i) {
            rows[i] = new QWidget;
            auto row = new QHBoxLayout(rows[i]);
            row->setContentsMargins(0, 0, 0, 0);
            row->addWidget(new QLabel("x" + QString::number(i + 1)));
            lo[i] = new QLineEdit("-5"); hi[i] = new QLineEdit("5");
            x[i] = new QLineEdit(i % 2 ? "-3" : "4");
            for (auto field : { lo[i],hi[i],x[i] }) {
                row->addWidget(field, 1);
                if (field != x[i]) connect(field, &QLineEdit::textEdited, this, [this] {preset->setCurrentIndex(4); });
            }
            form->addWidget(rows[i]);
        }
        form->addWidget(header("Метод и параметры"));
        method->addItems({ "Случайный поиск","Покоординатный спуск" });
        form->addWidget(method);
        form->addLayout(options);
        options->addRow("Вероятность p", prob);
        options->addRow("Начальный радиус δ", radius);
        options->addRow("Сжатие α", alpha);
        options->addRow("Seed", seed);
        options->addRow("Точность по оси", accuracy);
        options->addRow(header("Критерий остановки"));
        options->addRow(stop);
        options->addRow("Точность ε", eps);
        options->addRow("Без улучшений N", stall);
        options->addRow("Лимит итераций", limit);
        form->addStretch();
        auto right = new QVBoxLayout(display);
        auto top = new QHBoxLayout;
        title->setObjectName("heading");
        top->addWidget(title, 1); top->addWidget(axes);
        right->addLayout(top);
        right->addWidget(hint);
        right->addWidget(plot, 1);
        auto controls = new QHBoxLayout;
        controls->addWidget(new QLabel("<b>■</b> Старт   <font color='#d43446'>●</font> Точка"));
        controls->addWidget(slider, 1); controls->addWidget(play);
        right->addLayout(controls);
        for (auto l : { current,info }) {
            l->setWordWrap(true);
            l->setTextFormat(Qt::PlainText);
            l->setTextInteractionFlags(Qt::TextSelectableByMouse);
            right->addWidget(l);
        }
        info->setObjectName("result");
        setStyleSheet(R"(
        QWidget {background:#ffffff;color:#1c334d;font-size:14px;}
        QLabel#heading {font-size:17px;font-weight:bold;padding:6px 0;}
        QLabel#result {background:#ebf5f5;padding:12px;border-radius:8px;}
        QLineEdit,QComboBox {border:1px solid #bccdd9;border-radius:5px;padding:5px;}
        QLineEdit:focus,QComboBox:focus {border:1px solid #087772;}
        QLineEdit:disabled {background:#edf1f4;color:#95a2ac;}
        QPushButton {background:#096f6b;color:white;border-radius:6px;padding:9px 13px;font-weight:bold;}
        QPushButton:hover {background:#075551;}
        QPushButton:disabled {background:#8aaba9;}
        )");
        auto changed = qOverload<int>(&QComboBox::currentIndexChanged);
        for (auto box : { dim,preset,start }) connect(box, changed, this, &Window::setBox);
        connect(method, changed, this, &Window::changeMethod);
        connect(stop, changed, this, &Window::updateOptions);
        connect(axes, changed, this, &Window::changeSlice);
        connect(run, &QPushButton::clicked, this, &Window::launch);
        connect(&watcher, &QFutureWatcher<void>::finished, this, &Window::finish);
        connect(slider, &QSlider::valueChanged, this, &Window::showStep);
        connect(slider, &QSlider::sliderPressed, this, &Window::pause);
        connect(play, &QPushButton::clicked, this, [this] {
            if (timer.isActive()) { pause(); return; }
            if (slider->value() == slider->maximum()) slider->setValue(0);
            play->setText("Пауза");
            timer.start(std::clamp(6500 / std::max(1, slider->maximum()), 25, 450));
        });
        connect(&timer, &QTimer::timeout, this, [this] {
            slider->setValue(slider->value() + std::max(1, slider->maximum() / 300));
            if (slider->value() == slider->maximum()) pause();
        });
        setBox(); changeMethod(); launch();
    }
    ~Window() override {
        if (job) job->cancel = true;
        watcher.waitForFinished();
    }
};

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setStyle("Fusion");
    Window window;
    window.show();
    return app.exec();
}
