-- Split the Cava spectrum into four bands. Each trace uses one band's bins
-- across the full width and shares the same bottom baseline.
return {
  api_version = 1,
  bar_count = 256,
  render = function(ctx, canvas)
    local width = ctx.area.width
    local height = ctx.area.height
    local spectrum = ctx.data.bars or {}
    local sample_count = #spectrum
    local wave_count = 4
    if width <= 0 or height <= 0 or sample_count < 2 then
      return
    end

    local baseline = height * 0.88
    local peak = 0
    for _, level in ipairs(spectrum) do
      peak = math.max(peak, math.max(0, math.min(1, level)))
    end
    local base = ctx.theme.colors.primary
    if peak < 0.005 then
      canvas.rect(0, baseline - 2, width, 4, base, 2)
      return
    end

    local thickness = math.max(1.0, height * 0.006)
    local gradient_stops = {
      {
        {0.05, 0.78, 1.00, 1},
        {0.18, 0.36, 1.00, 1},
      },
      {
        {0.18, 0.95, 0.72, 1},
        {0.05, 0.62, 0.90, 1},
      },
      {
        {1.00, 0.78, 0.20, 1},
        {1.00, 0.32, 0.22, 1},
      },
      {
        {1.00, 0.34, 0.72, 1},
        {0.62, 0.28, 1.00, 1},
      },
    }
    for wave = wave_count, 1, -1 do
      local first_bin = math.floor((wave - 1) * sample_count / wave_count) + 1
      local last_bin = math.floor(wave * sample_count / wave_count)
      local point_count = last_bin - first_bin + 1
      local alpha = 0.38 + (wave / wave_count) * 0.5
      local stops = gradient_stops[wave]
      local start_color = stops[1]
      local end_color = stops[2]
      local function gradient_color(progress)
        return {
          start_color[1] + (end_color[1] - start_color[1]) * progress,
          start_color[2] + (end_color[2] - start_color[2]) * progress,
          start_color[3] + (end_color[3] - start_color[3]) * progress,
          base[4] * alpha,
        }
      end
      local function point(index)
        local bounded = math.max(1, math.min(point_count, index))
        local progress = (bounded - 1) / (point_count - 1)
        local sample_index = first_bin + bounded - 1
        local amplitude = math.max(0, math.min(1, spectrum[sample_index] or 0))
        return progress * width, baseline - amplitude * height * 0.76
      end

      local path = {}
      local subdivisions = 4
      for segment = 1, point_count - 1 do
        local x0, y0 = point(segment - 1)
        local x1, y1 = point(segment)
        local x2, y2 = point(segment + 1)
        local x3, y3 = point(segment + 2)
        for step = 0, subdivisions - 1 do
          local t = step / subdivisions
          local t2 = t * t
          local t3 = t2 * t
          local x = 0.5 * ((2 * x1) + (-x0 + x2) * t
              + (2 * x0 - 5 * x1 + 4 * x2 - x3) * t2
              + (-x0 + 3 * x1 - 3 * x2 + x3) * t3)
          local y = 0.5 * ((2 * y1) + (-y0 + y2) * t
              + (2 * y0 - 5 * y1 + 4 * y2 - y3) * t2
              + (-y0 + 3 * y1 - 3 * y2 + y3) * t3)
          local progress = ((segment - 1) + t) / math.max(1, point_count - 1)
          local color = gradient_color(progress)
          path[#path + 1] = {x, y, color[1], color[2], color[3], color[4]}
        end
      end
      local x, y = point(point_count)
      local color = gradient_color(1)
      path[#path + 1] = {x, y, color[1], color[2], color[3], color[4]}
      canvas.polyline(path, thickness)
    end
  end,
}
