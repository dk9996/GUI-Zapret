#pragma once

#include <QTableWidget>

// Расширение QTableWidget с надёжным drag&drop для перемещения строк целиком.
// Стандартный механизм Qt (InternalMove) для QTableWidget работает плохо —
// он копирует ячейки по одной и часто ломает целостность строки.
// Здесь переопределяем dropEvent: вычисляем целевую строку и сами вызываем
// перестановку через перемещение QTableWidgetItem-ов.
class DraggableTable : public QTableWidget
{
    Q_OBJECT
public:
    explicit DraggableTable(QWidget *parent = nullptr);

signals:
    // Эмиттится после успешного перемещения строки.
    // Параметры — старый и новый индексы.
    void rowMoved(int from, int to);

protected:
    void dropEvent(QDropEvent *event) override;

private:
    int dropRowIndex(const QPoint &pos) const;
};
