#ifndef CONFIGSELECTORDIALOG_H
#define CONFIGSELECTORDIALOG_H

#include <QDialog>
#include <QListWidget>
#include <QLineEdit>
#include <QLabel>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <QDir>

class ConfigSelectorDialog : public QDialog
{
    Q_OBJECT
    QListWidget *list;
    QLineEdit *newNameEdit;

public:
    ConfigSelectorDialog(const QString &root, QWidget *p = nullptr) : QDialog(p)
    {
        setWindowTitle("Select Configuration");
        resize(420, 400);

        auto *l = new QVBoxLayout(this);

        list = new QListWidget(this);
        list->addItem("(none — use defaults)");
        for (auto &n : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            list->addItem(n);
        l->addWidget(list);

        l->addWidget(new QLabel("Or create a new config:", this));
        newNameEdit = new QLineEdit(this);
        newNameEdit->setPlaceholderText("New config name (optional)");
        l->addWidget(newNameEdit);

        auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        l->addWidget(b);

        connect(b, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(b, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    }

    // Returns:
    //   - text typed in the new-name edit (if non-empty) — create this folder
    //   - selected list item name (existing folder)
    //   - empty string for "(none)" / no selection
    QString selected() const
    {
        QString typed = newNameEdit->text().trimmed();
        if (!typed.isEmpty())
            return typed;
        auto *i = list->currentItem();
        return (i && i->text() != "(none — use defaults)") ? i->text() : QString();
    }
};

#endif // CONFIGSELECTORDIALOG_H