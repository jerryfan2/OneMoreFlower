#pragma once

#include "common.hpp"
#include "tinyECS/components.hpp"
#include "render_system.hpp"
#include <functional>
#include <unordered_map>
#include <memory>
#include <random>

namespace DT {
    class Node {
    public:
        virtual ~Node() = default;
        virtual void process(Entity entity, float elapsed_ms) = 0;
    };

    class Action : public Node {
        std::function<void(Entity, float)> action;
    public:
        Action(std::function<void(Entity, float)> a) : action(a) {}
        void process(Entity entity, float elapsed_ms) override { action(entity, elapsed_ms); }
    };

    class Decision : public Node {
        std::function<bool(Entity)> condition;
        std::shared_ptr<Node> trueNode;
        std::shared_ptr<Node> falseNode;
    public:
        Decision(std::function<bool(Entity)> c, std::shared_ptr<Node> t, std::shared_ptr<Node> f) 
            : condition(c), trueNode(std::move(t)), falseNode(std::move(f)) {}
        void process(Entity entity, float elapsed_ms) override {
            if (condition(entity)) {
                if (trueNode) trueNode->process(entity, elapsed_ms);
            } else {
                if (falseNode) falseNode->process(entity, elapsed_ms);
            }
        }
    };

    // good for doing an action then going deeper into tree
    class Sequence : public Node {
        std::vector<std::shared_ptr<Node>> children;
    public:
        Sequence(std::vector<std::shared_ptr<Node>> nodes)
            : children(std::move(nodes)) {
        }

        Sequence() = default;

        void add_node(std::shared_ptr<Node> node) { children.push_back(std::move(node)); }
        void process(Entity entity, float elapsed_ms) override {
            for (auto& child : children) {
                child->process(entity, elapsed_ms);
            }
        }
    };
}

class AISystem
{
public:
	AISystem();
	void step(float elapsed_ms);
    static void trigger_all_boars_chase(Entity mama_boar_entity);

    RenderSystem* renderer_system = nullptr;
private:
    std::unordered_map<int, std::shared_ptr<DT::Node>> decision_trees;
};
