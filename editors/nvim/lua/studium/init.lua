-- Studium para Neovim. A base é a mesma do Vim (autoload/studium.vim); aqui fica o que só o Neovim oferece.
local M = {}

-- Usa vim.ui.select: se você tem Telescope, fzf-lua ou outro seletor, é ele que aparece.
function M.escolher(destinos)
  vim.ui.select(destinos, {
    prompt = 'Studium',
    format_item = function(d) return string.format('%-9s  %s  %s', d.kind, d.label, d.detail) end,
  }, function(d)
    if d then vim.fn['studium#abre'](d) end
  end)
end

-- Opcional, para quem prefere configurar em Lua: require('studium').setup { mapas = false }
function M.setup(opcoes)
  for nome, valor in pairs(opcoes or {}) do
    if nome == 'programa' then
      vim.g.studium_programa = valor
    else
      vim.g['studium_sem_' .. nome] = valor and 0 or 1
    end
  end
end

return M
