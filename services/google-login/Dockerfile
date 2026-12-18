FROM node:24-alpine
WORKDIR /app
COPY --chown=node:node server.mjs pages.mjs ./
USER node
CMD ["node", "server.mjs"]
