#pragma once

#include <QJsonValue>
#include <QList>
#include <QRectF>

#include <functional>
#include <vector>

// 画面の分け方。1 か所を左右か上下の 2 つに分けることを、何度でもくり返せる。
// 大きさは全体を 1 とした割合で持つ
class SplitTree
{
public:
    enum Side { Left, Right, Above, Below };
    struct Line {        // 2 つの間の境目
        QRectF area;     // 分ける前の所
        bool down = false; // 上下に分けている
        double part = 0.5; // 1 つ目の割合
    };

    explicit SplitTree(int tab = 0) { m_root.tab = tab; }

    QList<int> tabs() const; // 左から、上から
    QRectF area(int tab) const;
    QList<Line> lines() const;
    void setPart(int line, double part);

    void put(int beside, int tab, Side side); // beside の所を半分に分けて、side の側へ tab を入れる
    void remove(int tab);                     // 空いた所は、となりが広がって埋める
    bool turn(int tab);                       // tab とそのとなりの、左右と上下を入れ替える
    int next(int tab) const;                  // 一緒に分けている相手。無ければ 0
    int toward(int tab, Side side) const;     // その向きにあるもの。無ければ 0

    // 保存する時は、タブの番号の代わりに name が返す数を書く
    QJsonValue toJson(const std::function<int(int)> &name) const;
    static SplitTree fromJson(const QJsonValue &json, const std::function<int(int)> &tab);

private:
    struct Node {
        int tab = 0; // two が空の時だけ使う
        bool down = false;
        double part = 0.5;
        std::vector<Node> two;
    };
    using Visit = std::function<void(const Node &, const QRectF &)>;
    static void walk(const Node &node, const QRectF &area, const Visit &visit);
    static Node *find(Node &node, int tab);
    static Node *above(Node &node, int tab); // tab を直に分けている所
    static QJsonValue write(const Node &node, const std::function<int(int)> &name);
    static Node read(const QJsonValue &json, const std::function<int(int)> &tab, int depth);

    Node m_root;
};
