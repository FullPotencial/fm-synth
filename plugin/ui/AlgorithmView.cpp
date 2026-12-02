#include "AlgorithmView.h"

#include "../Parameters.h"
#include "Theme.h"
#include "fmsynth/Algorithms.h"

#include <functional>

namespace ui {

using namespace juce;

AlgorithmView::AlgorithmView(AudioProcessorValueTreeState& s) : state(s) {
    timerCallback();
    startTimerHz(15);
}

AlgorithmView::Routing AlgorithmView::read() const {
    Routing r;
    const auto value = [this](const String& id) {
        auto* p = state.getRawParameterValue(id);
        return p != nullptr ? p->load() : 0.0f;
    };
    for (int op = 1; op <= 6; ++op)
        r.active[static_cast<size_t>(op - 1)] = value("op" + String(op) + "_level") > 0.0f;

    const int alg = roundToInt(value("algorithm"));
    if (alg == params::kCustomAlgorithm) {
        for (int target = 1; target <= 6; ++target) {
            r.carrier[static_cast<size_t>(target - 1)] = value("op" + String(target) + "_out") > 0.0f;
            for (int source = 1; source <= 6; ++source) {
                if (value("mod_" + String(source) + "_to_" + String(target)) <= 0.0f)
                    continue;
                (source == target ? r.feedback : r.edges).push_back({source, target});
            }
        }
        return r;
    }
    const auto& a = fmsynth::getAlgorithm(alg + 1);
    for (int i = 0; i < a.numEdges; ++i)
        r.edges.push_back({a.edges[i].from, a.edges[i].to});
    r.feedback.push_back({a.feedback.from, a.feedback.to});
    for (int op = 1; op <= 6; ++op)
        r.carrier[static_cast<size_t>(op - 1)] = a.isCarrier(op);
    return r;
}

AlgorithmView::Layout AlgorithmView::layoutFor(const Routing& r) {
    Layout l;
    // Row: carriers at 0, each modulator one above the highest operator it
    // feeds. Bounded so loops in a custom matrix cannot recurse forever.
    std::array<int, 6> row{};
    row.fill(-1);
    for (int i = 0; i < 6; ++i)
        if (r.carrier[static_cast<size_t>(i)])
            row[static_cast<size_t>(i)] = 0;
    for (int pass = 0; pass < 6; ++pass)
        for (const auto& e : r.edges) {
            const int target = row[static_cast<size_t>(e.to - 1)];
            if (target >= 0 && e.from != e.to)
                row[static_cast<size_t>(e.from - 1)] = jmax(row[static_cast<size_t>(e.from - 1)], jmin(target + 1, 5));
        }
    // Unconnected operators sit on the bottom row too.
    for (auto& v : row)
        v = jmax(v, 0);

    // Columns: walk down from each carrier, giving leaves the next free
    // column and parents the middle of their children.
    std::array<bool, 6> placed{};
    float next = 0.0f;
    std::function<float(int, int)> place = [&](int op, int depth) -> float {
        const auto i = static_cast<size_t>(op - 1);
        if (placed[i] || depth > 6)
            return l.column[i];
        placed[i] = true;
        std::vector<float> children;
        for (int src = 6; src >= 1; --src)
            for (const auto& e : r.edges)
                if (e.to == op && e.from == src && e.from != op &&
                    row[static_cast<size_t>(src - 1)] == row[i] + 1 && !placed[static_cast<size_t>(src - 1)])
                    children.push_back(place(src, depth + 1));
        if (children.empty())
            l.column[i] = next++;
        else {
            float sum = 0.0f;
            for (float c : children)
                sum += c;
            l.column[i] = sum / static_cast<float>(children.size());
        }
        return l.column[i];
    };
    for (int op = 1; op <= 6; ++op)
        if (row[static_cast<size_t>(op - 1)] == 0)
            place(op, 0);
    for (int op = 1; op <= 6; ++op) // anything left (only reachable via loops)
        if (!placed[static_cast<size_t>(op - 1)])
            place(op, 0);

    l.row = row;
    l.numColumns = jmax(1.0f, next);
    for (int v : row)
        l.numRows = jmax(l.numRows, v + 1);
    return l;
}

void AlgorithmView::timerCallback() {
    auto r = read();
    String sig;
    for (const auto& e : r.edges)
        sig << e.from << e.to << ",";
    sig << "|";
    for (const auto& e : r.feedback)
        sig << e.from << e.to << ",";
    for (size_t i = 0; i < 6; ++i)
        sig << (r.carrier[i] ? "c" : "-") << (r.active[i] ? "a" : "-");
    if (sig == signature)
        return;
    signature = sig;
    routing = std::move(r);
    layout = layoutFor(routing);
    repaint();
}

void AlgorithmView::paint(Graphics& g) {
    auto area = getLocalBounds().toFloat().reduced(10.0f);
    area.removeFromBottom(14.0f); // room for the output line
    area.removeFromTop(8.0f);
    const float box = jmin(34.0f, area.getWidth() / jmax(3.0f, layout.numColumns) - 10.0f);
    const float colWidth = area.getWidth() / layout.numColumns;
    const float rowHeight = jmin(96.0f, (area.getHeight() - box) / static_cast<float>(jmax(1, layout.numRows - 1)));
    // Centre the drawing vertically.
    const float used = rowHeight * static_cast<float>(layout.numRows - 1) + box;
    const float bottom = area.getBottom() - (area.getHeight() - used) * 0.5f - box * 0.5f;

    for (size_t i = 0; i < 6; ++i) {
        const float cx = area.getX() + (layout.column[i] + 0.5f) * colWidth;
        const float cy = bottom - static_cast<float>(layout.row[i]) * rowHeight;
        boxes[i] = Rectangle<float>(box, box).withCentre({cx, cy});
    }

    const auto accent = colours::operators;
    // Output bus under the carriers.
    float left = 1e9f, right = -1e9f;
    for (size_t i = 0; i < 6; ++i)
        if (routing.carrier[i]) {
            left = jmin(left, boxes[i].getCentreX());
            right = jmax(right, boxes[i].getCentreX());
            g.setColour(colours::dim);
            g.drawLine(boxes[i].getCentreX(), boxes[i].getBottom(), boxes[i].getCentreX(), bottom + box * 0.5f + 8.0f,
                       1.5f);
        }
    if (left <= right) {
        g.setColour(colours::dim);
        g.drawLine(left, bottom + box * 0.5f + 8.0f, right, bottom + box * 0.5f + 8.0f, 1.5f);
    }

    g.setColour(colours::text.withAlpha(0.7f));
    for (const auto& e : routing.edges) {
        const auto& from = boxes[static_cast<size_t>(e.from - 1)];
        const auto& to = boxes[static_cast<size_t>(e.to - 1)];
        if (from.getCentreY() < to.getCentreY())
            g.drawArrow(Line<float>(from.getCentreX(), from.getBottom(), to.getCentreX(), to.getY()), 1.5f, 6.0f,
                        6.0f);
        else // same row or upwards (custom matrices): a curve around the side
        {
            Path p;
            p.startNewSubPath(from.getRight(), from.getCentreY());
            p.cubicTo(from.getRight() + 18.0f, from.getCentreY() - 24.0f, to.getRight() + 18.0f,
                      to.getCentreY() - 24.0f, to.getCentreX(), to.getY());
            g.strokePath(p, PathStrokeType(1.5f));
        }
    }

    g.setColour(colours::modulation);
    for (const auto& e : routing.feedback) {
        const auto& from = boxes[static_cast<size_t>(e.from - 1)];
        if (e.from == e.to) {
            Path loop;
            loop.startNewSubPath(from.getCentreX(), from.getY());
            loop.lineTo(from.getCentreX(), from.getY() - 8.0f);
            loop.lineTo(from.getRight() + 8.0f, from.getY() - 8.0f);
            loop.lineTo(from.getRight() + 8.0f, from.getCentreY());
            loop.lineTo(from.getRight(), from.getCentreY());
            g.strokePath(loop, PathStrokeType(1.5f));
        } else {
            const auto& to = boxes[static_cast<size_t>(e.to - 1)];
            Path loop;
            loop.startNewSubPath(from.getRight(), from.getCentreY());
            loop.lineTo(jmax(from.getRight(), to.getRight()) + 10.0f, from.getCentreY());
            loop.lineTo(jmax(from.getRight(), to.getRight()) + 10.0f, to.getCentreY());
            loop.lineTo(to.getRight(), to.getCentreY());
            float dashes[] = {4.0f, 3.0f};
            PathStrokeType(1.5f).createDashedStroke(loop, loop, dashes, 2);
            g.fillPath(loop);
        }
    }

    for (size_t i = 0; i < 6; ++i) {
        const auto& b = boxes[i];
        const bool carrier = routing.carrier[i];
        const bool active = routing.active[i];
        g.setColour(carrier ? accent.withAlpha(active ? 1.0f : 0.35f) : colours::track.brighter(active ? 0.25f : 0.0f));
        g.fillRoundedRectangle(b, 5.0f);
        if (static_cast<int>(i) + 1 == selected) {
            g.setColour(colours::text);
            g.drawRoundedRectangle(b.expanded(2.5f), 6.0f, 1.5f);
        }
        g.setColour(carrier ? colours::background : (active ? colours::text : colours::dim));
        g.setFont(FontOptions(15.0f, Font::bold));
        g.drawText(String(static_cast<int>(i) + 1), b, Justification::centred);
    }
}

void AlgorithmView::mouseUp(const MouseEvent& e) {
    for (size_t i = 0; i < 6; ++i)
        if (boxes[i].expanded(3.0f).contains(e.position) && onOperatorClicked)
            onOperatorClicked(static_cast<int>(i) + 1);
}

} // namespace ui
