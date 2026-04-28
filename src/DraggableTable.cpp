#include "DraggableTable.h"
#include <QDropEvent>
#include <QHeaderView>

DraggableTable::DraggableTable(QWidget *parent)
    : QTableWidget(parent)
{
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);

    setDragEnabled(true);
    setAcceptDrops(true);
    // ВАЖНО: НЕ используем InternalMove — Qt сам начинает копировать
    // ячейки и удалять "оригинал", что и приводило к удалению соседней строки.
    // Используем чистый DragDrop, а перемещение делаем сами в dropEvent.
    setDragDropMode(QAbstractItemView::DragDrop);
    setDragDropOverwriteMode(false);
    setDropIndicatorShown(true);

    // Чтобы строки не отображались по одной ячейке
    verticalHeader()->setVisible(false);
    verticalHeader()->setDefaultSectionSize(24);
}

int DraggableTable::dropRowIndex(const QPoint &pos) const
{
    QModelIndex idx = indexAt(pos);
    if (!idx.isValid())
        return rowCount() - 1; // дроп ниже всех — в самый конец
    return idx.row();
}

void DraggableTable::dropEvent(QDropEvent *event)
{
    if (event->source() != this) {
        QTableWidget::dropEvent(event);
        return;
    }

    const auto sel = selectionModel()->selectedRows();
    if (sel.isEmpty()) {
        event->ignore();
        return;
    }
    const int srcRow = sel.first().row();
    const int dstRow = dropRowIndex(event->position().toPoint());

    if (dstRow == srcRow || srcRow < 0 || dstRow < 0) {
        event->ignore();
        return;
    }

    // Перемещаем строку srcRow в позицию dstRow без insertRow/removeRow.
    // Логика: вырезаем все ячейки исходной строки, потом сдвигаем
    // промежуточные строки в нужную сторону, в освободившееся место
    // ставим вырезанные.
    const int cols = columnCount();

    // 1. Снимаем ячейки исходной строки
    QList<QTableWidgetItem*> rowItems;
    rowItems.reserve(cols);
    for (int c = 0; c < cols; ++c)
        rowItems << takeItem(srcRow, c);

    // 2. Сдвигаем промежуточные строки
    if (dstRow > srcRow) {
        // Перемещение вниз: строки [srcRow+1 .. dstRow] съезжают на одну вверх
        for (int r = srcRow; r < dstRow; ++r)
            for (int c = 0; c < cols; ++c)
                setItem(r, c, takeItem(r + 1, c));
    } else {
        // Перемещение вверх: строки [dstRow .. srcRow-1] съезжают на одну вниз
        for (int r = srcRow; r > dstRow; --r)
            for (int c = 0; c < cols; ++c)
                setItem(r, c, takeItem(r - 1, c));
    }

    // 3. Кладём наши ячейки в dstRow
    for (int c = 0; c < cols; ++c)
        setItem(dstRow, c, rowItems[c]);

    // Восстанавливаем выделение на новой позиции
    clearSelection();
    selectRow(dstRow);

    emit rowMoved(srcRow, dstRow);

    // ОЧЕНЬ ВАЖНО: НЕ вызываем event->acceptProposedAction() и не пробрасываем
    // в QTableWidget::dropEvent — иначе Qt дополнительно попытается удалить
    // "оригинал" строки, считая что был MoveAction, и сожрёт соседнюю.
    // Вместо этого просто игнорируем — Qt не сделает свою постобработку.
    event->setDropAction(Qt::IgnoreAction);
    event->accept();
}
