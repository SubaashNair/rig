#pragma once

#include <QPointer>
#include <QSortFilterProxyModel>

class SensorModel;

// One section of the sensors, such as the processor or a drive, as its own
// list, so the window can draw each part as a card that updates in place.
class SensorSection : public QSortFilterProxyModel {
    Q_OBJECT
    Q_PROPERTY(SensorModel *source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QString section READ section WRITE setSection NOTIFY sectionChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // The hottest temperature in the section, for the card's header; NaN when
    // the section has none.
    Q_PROPERTY(double hottest READ hottest NOTIFY hottestChanged)

public:
    explicit SensorSection(QObject *parent = nullptr);

    SensorModel *source() const { return m_source; }
    void setSource(SensorModel *source);
    QString section() const { return m_section; }
    void setSection(const QString &section);
    int count() const { return rowCount(); }
    double hottest() const { return m_hottest; }

signals:
    void sourceChanged();
    void sectionChanged();
    void countChanged();
    void hottestChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    void refresh();

    QPointer<SensorModel> m_source;
    QString m_section;
    double m_hottest;
    int m_count = 0;
};
