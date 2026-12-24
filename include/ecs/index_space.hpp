#pragma once

#include <cstdint>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <vector>

#include "entity.hpp"

template <typename T> class DenseComponentPool;

class IDenseStorageListener {
public:
  virtual ~IDenseStorageListener() = default;
  virtual void OnAdd() = 0;
};

class IndexSpace {
public:
  IndexSpace() = default;
  IndexSpace(const IndexSpace &) = delete;
  IndexSpace &operator=(const IndexSpace &) = delete;
  IndexSpace(IndexSpace &&) = default;
  IndexSpace &operator=(IndexSpace &&) = default;

  EntityID Create();
  EntityID Create(EntityID sparseID);

  // Create(EntityID) only ever adds a m_mapToDense entry when sparseID
  // differs from the dense id it was assigned (see index_space.cpp), so an
  // identity-mapped sparse id (the common case for a freshly-loaded Graph,
  // where sparse and dense ids coincide by construction) is recovered here
  // from m_mapToSparse -- a plain vector lookup -- before ever touching the
  // hash map, instead of paying for a hash map entry per entity that would
  // just map a number to itself.
  inline EntityID MapToDense(EntityID sparseID) const {
    if (sparseID < m_mapToSparse.size() && m_mapToSparse[sparseID] == sparseID)
      return sparseID;
    return m_mapToDense.at(sparseID);
  }
  inline EntityID MapToSparse(EntityID denseID) const {
    return m_mapToSparse[denseID];
  }

  size_t Size() const;

  template <typename T, typename... Args>
  DenseComponentPool<T> *SetPool(Args &&...args);
  template <typename T> DenseComponentPool<T> *GetPool() const;

private:
  uint32_t m_size = 0;
  std::unordered_map<EntityID, EntityID> m_mapToDense;
  std::vector<EntityID> m_mapToSparse;
  std::unordered_map<std::type_index, std::unique_ptr<IDenseStorageListener>>
      m_pools;
};

#include "index_space.tpp"
