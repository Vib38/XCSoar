// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Geo/GeoPoint.hpp"
#include "Terrain/RasterLocation.hpp"
#include "util/TrivialArray.hxx"

#include <array>
#include <cstdint>
#include <limits>
#include <vector>

class GlideGradient;
class RasterMap;

/**
 * Is a straight glide clear of terrain?  This looks at each terrain
 * pixel which is touched.  Unknown terrain is not clear.
 *
 * @param end the altitude is that after the glide
 */
[[gnu::pure]]
bool
IsGlideClear(const RasterMap &map, int safety_height,
             const AGeoPoint &start, const AGeoPoint &end) noexcept;

/**
 * A grid of nodes around the aircraft, each with the least height
 * lost by a glide which gets there around terrain.  The nodes are
 * aligned to terrain pixels, with the aircraft on one of them.
 *
 * Memory usage is 12 bytes per node.
 *
 * The caller must hold a lease on the terrain.
 */
class GlideGrid {
public:
  using Node = uint32_t;

  static constexpr float UNREACHED = std::numeric_limits<float>::infinity();

  /** Distances from the aircraft [m]. */
  struct Area {
    double west, east, north, south;
  };

private:
  using Offset = IntPoint2D;

  /**
   * The directions to go from a node.  With 16 of them, a path is at
   * most 3% longer than the shortest one.
   */
  static constexpr std::array<Offset, 16> NEIGHBOURS{{
    {1, 0}, {-1, 0}, {0, 1}, {0, -1},
    {1, 1}, {1, -1}, {-1, 1}, {-1, -1},
    {2, 1}, {2, -1}, {-2, 1}, {-2, -1},
    {1, 2}, {1, -2}, {-1, 2}, {-1, -2},
  }};

  const RasterMap &map;

  const int safety_height;

  const AGeoPoint start;

  SignedRasterLocation start_pixel;

  /** Terrain pixels between two nodes. */
  Offset step;

  /** The position of the aircraft in the grid. */
  Offset start_node;

  Offset size;

  /** Height lost on the way to each of the #NEIGHBOURS. */
  std::array<float, NEIGHBOURS.size()> neighbour_loss;

  /** Highest terrain around each node; negative: not yet calculated */
  std::vector<int> terrain;

  std::vector<float> loss;

  std::vector<Node> previous;

public:
  /**
   * @param node_distance the preferred distance between two nodes [m]
   * @param max_nodes the distance is increased for larger areas
   */
  GlideGrid(const RasterMap &map, const GlideGradient &gradient,
            int safety_height, const AGeoPoint &start, const Area &area,
            double node_distance, unsigned max_nodes) noexcept;

  std::size_t GetNodeCount() const noexcept {
    return loss.size();
  }

  Node GetStart() const noexcept {
    return start_node.y * size.x + start_node.x;
  }

  /** @return the height lost up to here, or #UNREACHED */
  float GetLoss(Node node) const noexcept {
    return loss[node];
  }

  /** @return the previous node on the best path to this one */
  Node GetPrevious(Node node) const noexcept {
    return previous[node];
  }

  /** The terrain pixel of the first node. */
  SignedRasterLocation GetFirstPixel() const noexcept {
    return GetPixel(0);
  }

  /** Terrain pixels between two nodes. */
  IntPoint2D GetStep() const noexcept {
    return step;
  }

  IntPoint2D GetSize() const noexcept {
    return size;
  }

  /** @return the location and the altitude of the aircraft there */
  [[gnu::pure]]
  AGeoPoint GetPoint(Node node) const noexcept;

  using NodeList = TrivialArray<Node, 16>;

  /**
   * Try to glide from this node to all neighbours.
   *
   * @return each neighbour with a better path than before
   */
  NodeList Expand(Node node) noexcept;

private:
  /** @return false if the neighbour is outside of the grid */
  bool GetNeighbour(Node node, Offset offset,
                    Node &neighbour) const noexcept;

  bool IsLegClear(Node node, Offset offset, Node neighbour,
                  float new_loss) noexcept;

  /** The highest terrain in the whole area around the node. */
  int GetTerrain(Node node) noexcept;

  SignedRasterLocation GetPixel(Node node) const noexcept;
};
