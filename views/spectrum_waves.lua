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

      for index = 1, point_count - 1 do
        local x0, y0 = point(index - 1)
        local x1, y1 = point(index)
        local x2, y2 = point(index + 1)
        local x3, y3 = point(index + 2)
        local tension = 1 / 6
        local progress = (index - 1) / math.max(1, point_count - 2)
        local color = gradient_color(progress)
        canvas.curve(x1, y1,
            x1 + (x2 - x0) * tension, y1 + (y2 - y0) * tension,
            x2 - (x3 - x1) * tension, y2 - (y3 - y1) * tension,
            x2, y2, color, thickness)
      end
    end
  end,
}
