-- Split the Cava spectrum into four bands. Each trace uses one band's bins
-- across the full width and shares the same bottom baseline.
return {
  api_version = 1,
  bar_count = 256,
  render = function(ctx, canvas)
    local width = math.max(0, ctx.area.width or 0)
    local height = math.max(0, ctx.area.height or 0)
    local spectrum = ctx.data.bars or {}
    local sample_count = #spectrum
    if width <= 0 or height <= 0 or sample_count < 2 then
      return
    end

    -- Use fewer overlapping traces when the view is vertically compact.
    local wave_count = height < 96 and 1 or height < 160 and 2
        or height < 256 and 3 or 4
    wave_count = math.min(wave_count, sample_count)
    local baseline = height * 0.86
    local peak = 0
    for _, level in ipairs(spectrum) do
      peak = math.max(peak, math.max(0, math.min(1, level)))
    end
    local base = ctx.theme.colors.primary
    if peak < 0.005 then
      local baseline_width = ctx.data.stroke_width or math.min(3, math.max(1,
          math.min(width, height) * 0.012))
      canvas.rect(0, baseline - baseline_width * 0.5, width,
                  baseline_width, base, baseline_width * 0.5)
      return
    end

    local thickness = ctx.data.stroke_width or
        math.max(1, math.min(4, math.min(width, height) * 0.008))
    local target_points = math.max(2, math.min(256, math.floor(width / 4)))
    local subdivisions = width < 600 and 2 or 4
    -- Keep the multi-band palette tied to theme roles. Each role is intended
    -- for visible foreground content, so the traces adapt to light and dark
    -- surfaces without baking a fixed RGB palette into the view.
    local gradient_stops = {
      {ctx.theme.colors.primary, ctx.theme.colors.focus},
      {ctx.theme.colors.focus, ctx.theme.colors.on_surface},
      {ctx.theme.colors.on_surface, ctx.theme.colors.error},
      {ctx.theme.colors.error, ctx.theme.colors.primary},
    }
    for wave = wave_count, 1, -1 do
      local first_bin = math.floor((wave - 1) * sample_count / wave_count) + 1
      local last_bin = math.floor(wave * sample_count / wave_count)
      local source_count = last_bin - first_bin + 1
      local point_count = math.max(2, math.min(source_count, target_points))
      local stops = gradient_stops[wave]
      local start_color = stops[1]
      local end_color = stops[2]
      local function gradient_color(progress)
        return {
          start_color[1] + (end_color[1] - start_color[1]) * progress,
          start_color[2] + (end_color[2] - start_color[2]) * progress,
          start_color[3] + (end_color[3] - start_color[3]) * progress,
          base[4],
        }
      end
      local function point(index)
        local bounded = math.max(1, math.min(point_count, index))
        local progress = (bounded - 1) / math.max(1, point_count - 1)
        local first = first_bin + math.floor((bounded - 1) * source_count /
                                             point_count)
        local last = math.max(first, first_bin +
            math.floor(bounded * source_count / point_count) - 1)
        last = math.min(last_bin, last)
        local amplitude = 0
        for sample_index = first, last do
          amplitude = math.max(amplitude,
              math.max(0, math.min(1, spectrum[sample_index] or 0)))
        end
        return progress * width, baseline - amplitude * height * 0.76
      end

      local path = {}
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
