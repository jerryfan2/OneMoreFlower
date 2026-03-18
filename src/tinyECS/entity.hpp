#pragma once

// Unique identifier for all entities
class Entity
{
    unsigned int m_id = 0;
    static unsigned int id_count;   // defaults to 0 (invalid), need to init 1
    struct InvalidTag {};

    explicit Entity(InvalidTag) : m_id(0) {}

public:

    Entity()
    {
        // ensure that each entity gets a unique ID
        m_id = id_count++; // assign and increment
    }

    /*
    Entity(Entity& e)
    {
        m_id = e.m_id;
    }
    */

    ~Entity()
    {
    }

    static Entity invalid() { return Entity(InvalidTag{}); }

    bool is_valid() const { return m_id != 0; }

    bool operator==(const Entity &other) const { return m_id == other.m_id; }
    bool operator!=(const Entity &other) const { return m_id != other.m_id; }

    operator unsigned int() const { return m_id; } // enables automatic casting to int

    unsigned int id() const { return m_id; }
};
