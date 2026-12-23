# Route map contract v1

route-map-v1.fixture.json is the shared fixture for the PickerApp server, PickerApp H5 and the ROS Picker Studio mirror.

The upload request is POST /api/vehicle-status/route-map with { vehicleId, authKey, map }. The vehicle credential is accepted only on this route. The uploaded map image is an 8-bit P5 PGM in map.image.data_base64.

The authenticated app reads the metadata from /api/vehicles/:vehicleId/route-maps/:mapId and the converted PNG from /api/vehicles/:vehicleId/route-maps/:mapId/image. Static map data never belongs in the status history or status WebSocket payload.

map_id is an opaque lower-case identifier. A changed map must use a new identifier before the vehicle reports that identifier in route_visualization. A valid pose has numeric x, y and yaw. An invalid pose uses null coordinates, an empty zone_ids array and nearest_edge: null.
