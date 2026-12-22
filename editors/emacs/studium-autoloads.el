;;; studium-autoloads.el --- Carga automática  -*- lexical-binding: t; -*-

;; O Emacs lê este arquivo ao iniciar, por estar no diretório de pacotes.
;; O restante só é carregado quando um documento do Studium é aberto.

;;; Code:

(let ((directory (file-name-directory (or load-file-name buffer-file-name))))
  (add-to-list 'load-path (directory-file-name directory))
  (add-to-list 'custom-theme-load-path directory))

(autoload 'global-studium-mode "studium" "Reconhece os documentos dos projetos do Studium." t)
(autoload 'studium-maybe-enable "studium" nil nil)
(autoload 'studium-go "studium" "Abre um documento ou uma entrada da agenda pelo nome." t)
(autoload 'studium-panel "studium" "Abre o painel do Studium." t)
(autoload 'studium-agenda "studium" "Mostra a agenda do Org para o projeto." t)

(defun studium--detect ()
  "Carrega o Studium na primeira vez que um documento de projeto é aberto."
  (when (and buffer-file-name (string-match-p "/Proiecta/[a-z0-9-]+/" buffer-file-name))
    (remove-hook 'find-file-hook #'studium--detect)
    (require 'studium)))
(add-hook 'find-file-hook #'studium--detect)

(provide 'studium-autoloads)
;;; studium-autoloads.el ends here
